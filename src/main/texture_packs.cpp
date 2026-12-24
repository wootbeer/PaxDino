// Texture packs: see include/trw_texture_packs.h. RT64 loads both kinds; the
// Rice ones through lib-patches/rt64/0024.
#include "trw_texture_packs.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "librecomp/mods.hpp"
#include "recompui/config.h"
#include "recompui/recompui.h"
#include "recompui/renderer.h"
#include "render/rt64_rice_packs.h"
#include "util/file.h"

#if defined(__ANDROID__)
#include <algorithm>
#include <cctype>

#include "miniz.h"
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#endif

namespace fs = std::filesystem;

namespace {
    const std::string option_id = "texture_packs";
    std::atomic<bool> session_off = false;

    fs::path folder() {
        return recompui::file::get_app_folder_path() / "texture_packs";
    }

    bool option_on() {
        return std::get<bool>(recompui::config::get_graphics_config().get_option_value(option_id));
    }

    void rt64_packs_reordered(recomp::mods::ModContext&) {
        recompui::renderer::trigger_texture_pack_update();
    }

    void rt64_pack_enabled(recomp::mods::ModContext& context, const recomp::mods::ModHandle& mod) {
        recompui::renderer::enable_texture_pack(context, mod);
    }

    void rt64_pack_disabled(recomp::mods::ModContext&, const recomp::mods::ModHandle& mod) {
        recompui::renderer::disable_texture_pack(mod);
    }

#if defined(__ANDROID__)
    // The folder is in the app's private storage, which no file manager can
    // open: a pack comes in as its .zip. Each pack gets a folder, with the
    // textures straight in it (their names alone say which texture they are,
    // and a name in the .zip can't lead out of the folder).
    void install_picked(const fs::path& path) {
        auto tell = [](const std::string& text) {
            recompui::open_info_prompt("Texture Packs", text, "OK", [] {});
        };
        mz_zip_archive zip{};
        if (!mz_zip_reader_init_file(&zip, path.string().c_str(), 0)) {
            tell("That file couldn't be opened. Choose a Rice texture pack's .zip file.");
            return;
        }
        std::string name = path.stem().string();
        std::replace_if(name.begin(), name.end(), [](unsigned char c) { return c < 0x80 && !std::isalnum(c) && c != '-'; }, '_');
        const fs::path pack = folder() / (name.empty() ? "pack" : name);
        std::error_code ec;
        size_t installed = 0;
        bool failed = false;
        for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&zip) && !failed; i++) {
            mz_zip_archive_file_stat stat;
            if (!mz_zip_reader_file_stat(&zip, i, &stat) || stat.m_is_directory) {
                continue;
            }
            std::string file = stat.m_filename;
            file = file.substr(file.find_last_of("/\\") + 1);
            std::string extension = fs::path(file).extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            if ((extension != ".png" && extension != ".dds") || file.find('#') == std::string::npos) {
                continue;
            }
            fs::create_directories(pack, ec);
            if (mz_zip_reader_extract_to_file(&zip, i, (pack / file).string().c_str(), 0)) {
                installed++;
            }
            else {
                fs::remove(pack / file, ec);
                failed = true;
            }
        }
        mz_zip_reader_end(&zip);
        printf("[TRW] texture packs: %zu textures from %s%s\n", installed, name.c_str(), failed ? ", then it failed" : "");
        if (failed) {
            fs::remove_all(pack, ec);
            tell("The pack couldn't be unpacked: the .zip may be damaged, or the device may be out of space.");
        }
        else if (installed == 0) {
            tell("There are no Rice textures in that file. RT64 packs (.rtz) go in the Mods tab, with Install Mods.");
        }
        else {
            recompui::config::get_graphics_config().update_option_value(option_id, true);
            recompui::config::get_graphics_config().save_config();
            trw::texture_packs::apply(); // on already: the new textures
            tell("Installed " + std::to_string(installed) + " textures.");
        }
    }

    void remove_packs() {
        std::error_code ec;
        if (fs::is_empty(folder(), ec) || ec) {
            recompui::open_info_prompt("Texture Packs", "No Rice packs are installed.", "OK", [] {});
            return;
        }
        recompui::open_choice_prompt("Remove the Rice texture packs?",
            "Every pack added with Install Pack is deleted. RT64 packs in the Mods tab stay.",
            "Remove", "Cancel",
            [] {
                std::error_code ec;
                fs::remove_all(folder(), ec);
                trw::texture_packs::apply();
            },
            [] {}, recompui::ButtonStyle::Danger, recompui::ButtonStyle::Tertiary);
    }
#else
    void open_folder() {
        std::error_code ec;
        fs::create_directories(folder(), ec);
#ifdef _WIN32
        ShellExecuteW(nullptr, L"open", folder().wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
        std::string command = "xdg-open \"" + folder().string() + "\" >/dev/null 2>&1 &";
        int result = std::system(command.c_str());
        (void)result;
#endif
    }
#endif
}

void trw::texture_packs::register_rt64_packs() {
    const recomp::mods::ModContentType type{
        .content_filename = "rt64.json",
        .allow_runtime_toggle = true,
        .on_enabled = rt64_pack_enabled,
        .on_disabled = rt64_pack_disabled,
        .on_reordered = rt64_packs_reordered,
    };
    const recomp::mods::ModContentTypeId id = recomp::mods::register_mod_content_type(type);
    // A pack on its own: only textures, and no mod.json needed (it's then for
    // either ROM).
    recomp::mods::register_mod_container_type("rtz", { id }, false);
}

void trw::texture_packs::add_option(recomp::config::Config& graphics) {
    graphics.add_bool_option(
        option_id,
        "Texture Packs",
#if defined(__ANDROID__)
        "Uses the Rice texture packs (the kind made for emulators) you add with <b>Install Pack</b>, as a .zip file."
#else
        "Uses the Rice texture packs (the kind made for emulators, in a hires_texture folder) in the "
        "<b>texture_packs</b> folder. <b>Reload</b> picks up one you just added."
#endif
        "<br/><br/>"
        "RT64 packs (.rtz) go in the Mods tab instead.",
        true
    );
    graphics.add_option_change_callback(option_id,
        [](recomp::config::ConfigValueVariant value, recomp::config::ConfigValueVariant prev, recomp::config::OptionChangeContext context) {
            // This tab's changes count once applied.
            if (context == recomp::config::OptionChangeContext::Permanent && value != prev) {
                apply();
            }
        });
    recompui::config::set_option_disabled_while(option_id, [] { return session_off.load(); });
#if defined(__ANDROID__)
    recompui::config::add_option_button(option_id, "Install Pack", [] {
        recompui::file::open_file_dialog([](bool success, const fs::path& path) {
            if (success) {
                install_picked(path);
            }
        });
    });
    recompui::config::add_more_option_button(option_id, "Remove Packs", [] { remove_packs(); });
#else
    recompui::config::add_option_button(option_id, "Open Folder", [] { open_folder(); });
    recompui::config::add_more_option_button(option_id, "Reload", [] { apply(); });
#endif
}

void trw::texture_packs::apply() {
    std::error_code ec;
    fs::create_directories(folder(), ec);
    std::vector<fs::path> folders;
    if (!session_off) {
        // Even with the option off or no packs, so turning it on or adding
        // one in a match changes the textures already on screen too.
        RT64::keepRiceKeys();
        if (option_on()) {
            folders.push_back(folder());
        }
    }
    RT64::setRiceTextureDirectories(folders);
    recompui::renderer::trigger_texture_pack_update();
}

void trw::texture_packs::disable_for_session() {
    session_off = true;
    apply();
}
