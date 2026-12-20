// Android: the GPU Driver option on the Graphics tab. A custom Vulkan driver
// (Mesa's Turnip on Snapdragon) is installed by the Java side
// (GpuDriverInstaller) into gpu_drivers/NAME/ in the app's storage, with
// library.txt naming its library, and opened here with libadrenotools
// (gpu_driver/gpu_driver.c) for plume to load Vulkan from
// (lib-patches/plume/0014).
#include "trw_android.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include <dlfcn.h>
#include <jni.h>
#include <unistd.h>

#include "SDL.h"
#include "SDL_system.h"

#include "librecomp/config.hpp"
#include "recompui/config.h"
#include "recompui/recompui.h"
#include "util/file.h"
#include "plume/plume_vulkan.h"

extern "C" {
#include "gpu_driver/gpu_driver.h"
}

namespace RT64 {
    extern std::atomic<uint32_t> UberPipelinesReady;
    extern std::atomic<uint32_t> UberPipelinesTotal;
    extern std::atomic<uint64_t> GameFramesPresented;
}

namespace fs = std::filesystem;

namespace {
    const std::string option_id = "gpu_driver";
    // Folder names of the installed drivers; value i + 1 in the option is drivers[i].
    std::vector<std::string> drivers;
    // The driver opened this run, if any: its files stay until the next start.
    std::string loaded_driver;

    fs::path drivers_dir() {
        return fs::current_path() / "gpu_drivers"; // the app's storage (android_startup.cpp)
    }
    fs::path guard_path() {
        return drivers_dir() / "trying";
    }
    // A driver just installed: picked at the next start, when it's in the option's list.
    fs::path pending_path() {
        return drivers_dir() / "pending.txt";
    }
    // Drivers to remove (a name a line): deleted at the next start, as the one in use can't be
    // let go of while the game runs.
    fs::path remove_path() {
        return drivers_dir() / "remove.txt";
    }

    std::string read_line(const fs::path& path) {
        std::ifstream in(path);
        std::string line;
        std::getline(in, line);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.pop_back();
        }
        return line;
    }

    // A static String method of PaxDinoActivity taking one String (or none).
    std::string call_activity(const char* method, const char* arg) {
        JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
        jobject activity = (jobject)SDL_AndroidGetActivity();
        if (env == nullptr || activity == nullptr) {
            return {};
        }
        jclass cls = env->GetObjectClass(activity);
        jmethodID mid = env->GetStaticMethodID(cls, method,
            arg ? "(Ljava/lang/String;)Ljava/lang/String;" : "()Ljava/lang/String;");
        std::string out;
        if (mid != nullptr) {
            jstring jarg = arg ? env->NewStringUTF(arg) : nullptr;
            jstring res = (jstring)(arg ? env->CallStaticObjectMethod(cls, mid, jarg) : env->CallStaticObjectMethod(cls, mid));
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                res = nullptr;
            }
            if (res != nullptr) {
                const char* s = env->GetStringUTFChars(res, nullptr);
                if (s != nullptr) {
                    out = s;
                    env->ReleaseStringUTFChars(res, s);
                }
                env->DeleteLocalRef(res);
            }
            if (jarg != nullptr) {
                env->DeleteLocalRef(jarg);
            }
        }
        else if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(activity);
        return out;
    }

    // The name shown for a driver: its folder's name (from the .zip's) is one
    // long word, as "Mesa_Turnip_Driver_v26.0.0_-_R7_Vulkan_1.4", which
    // can't wrap and runs over the next one. In words, without the ones every
    // driver has: "Turnip v26.0.0 R7".
    std::string driver_label(const std::string& name) {
        std::vector<std::string> words;
        std::string word;
        auto flush = [&] {
            if (!word.empty() && word != "-") {
                words.push_back(word);
            }
            word.clear();
        };
        for (char c : name) {
            if (c == '_' || c == ' ') {
                flush();
            }
            else {
                word += c;
            }
        }
        flush();
        auto lower = [](std::string w) {
            for (char& c : w) {
                c = (char)std::tolower((unsigned char)c);
            }
            return w;
        };
        std::vector<std::string> kept;
        for (size_t i = 0; i < words.size(); i++) {
            std::string w = lower(words[i]);
            if (w == "mesa" || w == "driver" || w == "drivers") {
                continue;
            }
            if (w == "vulkan") {
                // and its version after it: "Vulkan 1.4"
                if (i + 1 < words.size() && !words[i + 1].empty() && std::isdigit((unsigned char)words[i + 1][0])) {
                    i++;
                }
                continue;
            }
            kept.push_back(words[i]);
        }
        if (kept.empty()) {
            kept = words;
        }
        std::string label;
        for (const std::string& w : kept) {
            label += (label.empty() ? "" : " ") + w;
        }
        return label.empty() ? name : label;
    }

    void install_picked(const fs::path& path) {
        std::string result = call_activity("installGpuDriver", path.string().c_str());
        if (result.rfind("ok:", 0) == 0) {
            std::string name = result.substr(3);
            std::ofstream(pending_path()) << name << "\n";
            // Removed earlier this run and installed again: it stays.
            std::error_code ec;
            if (fs::exists(remove_path(), ec)) {
                std::vector<std::string> keep;
                {
                    std::ifstream in(remove_path());
                    std::string line;
                    while (std::getline(in, line)) {
                        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
                            line.pop_back();
                        }
                        if (!line.empty() && line != name) {
                            keep.push_back(line);
                        }
                    }
                }
                std::ofstream out(remove_path(), std::ios::trunc);
                for (const std::string& line : keep) {
                    out << line << "\n";
                }
            }
            printf("[TRW] gpu driver: installed %s\n", name.c_str());
            // The prompts show plain text (no markup).
            recompui::open_info_prompt("GPU Driver",
                "Installed \"" + driver_label(name) + "\". Close PaxDino and open it again: it's picked "
                "under GPU Driver then.",
                "OK", [] {});
        }
        else {
            std::string why = result.rfind("error:", 0) == 0 ? result.substr(6) : std::string("it couldn't be installed");
            printf("[TRW] gpu driver: install failed: %s\n", why.c_str());
            recompui::open_info_prompt("GPU Driver",
                "That file couldn't be installed (" + why + "). Choose a driver's .zip (as Turnip "
                "releases come) or its .so file.",
                "OK", [] {});
        }
    }
}

void trw::android::add_gpu_driver_option(recomp::config::Config& graphics) {
    std::vector<recomp::config::ConfigOptionEnumOption> options = {
        {0u, "system", "Phone's own"},
    };
    std::error_code ec;
    // Those Remove Driver took away last run, before the list is made.
    if (fs::exists(remove_path(), ec)) {
        std::ifstream in(remove_path());
        std::string name;
        while (std::getline(in, name)) {
            while (!name.empty() && (name.back() == '\r' || name.back() == ' ')) {
                name.pop_back();
            }
            // Only a folder right in gpu_drivers/ (never a path out of it).
            if (!name.empty() && name[0] != '.' && name.find('/') == std::string::npos && name != "tmp") {
                fs::remove_all(drivers_dir() / name, ec);
                printf("[TRW] gpu driver: removed %s\n", name.c_str());
            }
        }
        in.close();
        fs::remove(remove_path(), ec);
    }
    for (const fs::directory_entry& entry : fs::directory_iterator(drivers_dir(), ec)) {
        std::string name = entry.path().filename().string();
        if (entry.is_directory(ec) && !name.empty() && name[0] != '.' && fs::is_regular_file(entry.path() / "library.txt", ec)) {
            drivers.push_back(name);
        }
    }
    std::sort(drivers.begin(), drivers.end());
    std::vector<std::string> labels;
    for (const std::string& driver : drivers) {
        labels.push_back(driver_label(driver));
    }
    for (size_t i = 0; i < drivers.size(); i++) {
        // Two that read the same once shortened keep their whole names.
        bool same = std::count(labels.begin(), labels.end(), labels[i]) > 1;
        std::string label = same ? drivers[i] : labels[i];
        if (same) {
            std::replace(label.begin(), label.end(), '_', ' ');
        }
        options.emplace_back(uint32_t(i + 1), drivers[i], label);
    }
    graphics.add_enum_option(
        option_id,
        "GPU Driver",
        "For Snapdragon (Adreno) phones and handhelds: a custom Vulkan driver such as Turnip can run "
        "faster or fix wrong graphics. <b>Install Driver</b> takes a driver's .zip; <b>Remove Driver</b> "
        "takes away the one picked here.<br/><br/>"
        "A change takes effect the next time PaxDino starts. If a driver doesn't start, the phone's "
        "own is used again.",
        options,
        0u
    );
    recompui::config::add_option_button(option_id, "Install Driver", [] {
        recompui::file::open_file_dialog([](bool success, const fs::path& path) {
            if (success) {
                install_picked(path);
            }
        });
    });
    recompui::config::add_more_option_button(option_id, "Remove Driver", [labels = options] {
        recomp::config::Config& graphics = recompui::config::get_graphics_config();
        uint32_t choice = std::get<uint32_t>(graphics.get_option_value(option_id));
        bool any = false;
        for (uint32_t i = 1; i <= drivers.size(); i++) {
            any = any || !recompui::config::is_enum_choice_hidden(option_id, i);
        }
        if (!any) {
            recompui::open_info_prompt("GPU Driver", "No custom drivers are installed.", "OK", [] {});
            return;
        }
        if (choice == 0 || choice > drivers.size()) {
            recompui::open_info_prompt("GPU Driver",
                "Pick the driver to remove under GPU Driver first, then press Remove Driver.", "OK", [] {});
            return;
        }
        std::string name = drivers[choice - 1];
        std::string label = labels[choice].name;
        recompui::open_choice_prompt("Remove this GPU driver?",
            "\"" + label + "\" is deleted, and the phone's own driver is used.",
            "Remove", "Cancel",
            [name, label, choice] {
                recomp::config::Config& graphics = recompui::config::get_graphics_config();
                graphics.update_option_value(option_id, 0u);
                graphics.save_config();
                recompui::config::hide_enum_choice(graphics, option_id, choice);
                if (name == loaded_driver) {
                    // In use: its files go at the next start.
                    std::ofstream(remove_path(), std::ios::app) << name << "\n";
                    printf("[TRW] gpu driver: %s to be removed at the next start\n", name.c_str());
                    recompui::open_info_prompt("GPU Driver",
                        "Removed \"" + label + "\". It's still running until you close PaxDino; the "
                        "phone's own driver is used from the next start.", "OK", [] {});
                }
                else {
                    std::error_code ec;
                    fs::remove_all(drivers_dir() / name, ec);
                    printf("[TRW] gpu driver: removed %s%s\n", name.c_str(), ec ? " (some files stayed)" : "");
                    recompui::open_info_prompt("GPU Driver", "Removed \"" + label + "\".", "OK", [] {});
                }
            },
            [] {}, recompui::ButtonStyle::Danger, recompui::ButtonStyle::Tertiary);
    });
}

void trw::android::load_gpu_driver() {
    recomp::config::Config& graphics = recompui::config::get_graphics_config();
    std::error_code ec;

    // A driver installed last run: pick it now that it's in the list.
    if (fs::exists(pending_path(), ec)) {
        std::string pending = read_line(pending_path());
        fs::remove(pending_path(), ec);
        for (size_t i = 0; i < drivers.size(); i++) {
            if (drivers[i] == pending) {
                graphics.update_option_value(option_id, uint32_t(i + 1));
                graphics.save_config();
                break;
            }
        }
    }

    uint32_t choice = std::get<uint32_t>(graphics.get_option_value(option_id));
    if (choice == 0 || choice > drivers.size()) {
        fs::remove(guard_path(), ec);
        printf("[TRW] gpu driver: the phone's own\n");
        return;
    }
    const std::string& name = drivers[choice - 1];
    fs::create_directories(drivers_dir(), ec);
    std::string guard = guard_path().string();
    if (!gpu_driver_guard_begin(guard.c_str())) {
        // The last start with it didn't get as far as showing the game.
        printf("[TRW] gpu driver: %s didn't start last time; the phone's own now\n", name.c_str());
        gpu_driver_guard_end(guard.c_str());
        graphics.update_option_value(option_id, 0u);
        graphics.save_config();
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "PaxDino",
            ("The GPU driver " + name + " didn't start last time, so the phone's own driver is used "
             "again. You can pick it again under Graphics, GPU Driver.").c_str(), nullptr);
        return;
    }

    fs::path dir = drivers_dir() / name;
    std::string lib = read_line(dir / "library.txt");
    fs::path tmp = drivers_dir() / "tmp";
    fs::create_directories(tmp, ec);
    std::string native = call_activity("nativeLibraryDir", nullptr);
    char err[512] = "";
    void* handle = nullptr;
    if (lib.empty()) {
        snprintf(err, sizeof(err), "no library.txt");
    }
    else if (native.empty()) {
        snprintf(err, sizeof(err), "no native library folder");
    }
    else {
        handle = gpu_driver_open((dir.string() + "/").c_str(), lib.c_str(), (native + "/").c_str(),
                                 (tmp.string() + "/").c_str(), err, sizeof(err));
    }
    if (handle == nullptr) {
        printf("[TRW] gpu driver: %s (%s) couldn't be opened: %s; the phone's own\n", name.c_str(), lib.c_str(), err);
        gpu_driver_guard_end(guard.c_str());
        graphics.update_option_value(option_id, 0u);
        graphics.save_config();
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "PaxDino",
            ("The GPU driver " + name + " couldn't be opened (" + std::string(err) + "), so the phone's own "
             "driver is used. Try installing it again, or another version.").c_str(), nullptr);
        return;
    }
    plume::SetAndroidVulkanGetInstanceProcAddr((PFN_vkGetInstanceProcAddr)dlsym(handle, "vkGetInstanceProcAddr"));
    loaded_driver = name;
    printf("[TRW] gpu driver: %s (%s) in place of the phone's own\n", name.c_str(), lib.c_str());

    // The guard stays until the driver has made the game's pipelines or shown a frame of it (a
    // driver that crashes does so by then), or for a minute: a player can stay in the launcher.
    std::thread([guard] {
        for (int i = 0; i < 600; i++) {
            uint32_t total = RT64::UberPipelinesTotal.load();
            if ((total > 0 && RT64::UberPipelinesReady.load() >= total) || RT64::GameFramesPresented.load() > 0) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        gpu_driver_guard_end(guard.c_str());
    }).detach();
}

// A quit or the app sent to the background: the driver ran (a driver that fails does so while
// the game starts), so a guard still there doesn't count against it at the next start.
void trw::android::gpu_driver_ran() {
    std::error_code ec;
    if (fs::exists(guard_path(), ec)) {
        gpu_driver_guard_end(guard_path().string().c_str());
    }
}
