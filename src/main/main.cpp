// Entry point that wires this project's recompiled game code up to
// N64ModernRuntime (ultramodern + librecomp) and RecompFrontend
// (recompui + recompinput): graphics/window, audio, input and config
// callbacks. Game-specific behaviour lives in src/game/.
//
// Launcher/UI assets: the Exo 2 UI font, Noto Emoji and PromptFont (which
// RecompFrontend loads itself), each with its license in assets/, and our
// own icons (tools/make_icons.py).
//
// The launcher menu is the library's default one, less Controls and Mods
// (tabs of Settings), plus Netplay and Add to Steam (launcher_init below).

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <cinttypes>
#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <exception>

#include "nfd.h"

#include "ultramodern/ultra64.h"
#include "ultramodern/ultramodern.hpp"

#define SDL_MAIN_HANDLED
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <TlHelp32.h>
#include <shellapi.h>
#pragma comment(lib, "Shell32.lib")
#include "SDL.h"
#include "SDL_syswm.h"
#else
#include "SDL2/SDL.h"
#include <spawn.h>
#include <unistd.h>
extern char** environ;
#endif

#include "recompui/recompui.h"
#include "plume/plume_render_interface.h"
#include "recompui/program_config.h"
#include "recompui/renderer.h"
#include "recompui/config.h"
#include "util/file.h"

#include "recompinput/input_state.h"
#include "recompinput/input_events.h"
#include "recompinput/profiles.h"
#include "recompinput/players.h"

#include "librecomp/game.hpp"
#include "librecomp/helpers.hpp"

#include "trw_config.h"
#include "trw_chat.h"
#include "trw_controls.h"
#include "trw_netplay.h"
#include "trw_update.h"
#include "trw_online_menu.h"
#include "trw_portable.h"
#include "trw_command_line.h"
#include "trw_restart.h"
#include "trw_game_version.h"
#include "trw_android.h"
#include "trw_steam.h"
#include "trw_crosshair.h"
#include "trw_launcher_art.h"
#include "trw_presets.h"
#include "trw_music.h"
#include "trw_texture_packs.h"

#if defined(TRW_HAS_APP_ICON)
#include "icon_bytes.h"
#include "stb/stb_image.h"
#endif

// Generated into RecompiledFuncs/funcs.h by N64Recomp from turokrw.us.toml
// (trw_entrypoint, 0x00200400, renamed -- see [input] entrypoint there).
extern "C" void recomp_entrypoint(uint8_t* rdram, recomp_context* ctx);

namespace trw {
    void init_tlb_views(uint8_t* rdram, recomp_context* ctx); // src/game/tlb_views.cpp
    void on_thread_create(uint8_t* rdram, recomp_context* ctx); // src/game/tlb_views.cpp
}

// register_overlays.cpp -- wires N64Recomp's generated function-address
// lookup table into librecomp's runtime overlay system. Without this,
// indirect calls (function pointers/jump tables) fail with "Failed to find
// function at 0x..." -- see that file's own comment for the full story.
void register_trw_overlays();
#ifdef TRW_HAS_PAL
// The PAL ROM's (register_overlays_pal.cpp, RecompiledFuncsPal; docs/PAL.md).
void register_trw_overlays_pal();
extern "C" void recomp_entrypoint_pal(uint8_t* rdram, recomp_context* ctx);
#endif

// Each game's before_init_callback: the ROM's version and function tables.
static void before_init_us() {
    fprintf(stderr, "[TRW] running the USA ROM\n");
    trw::set_game_version(trw::GameVersion::US);
    register_trw_overlays();
}
#ifdef TRW_HAS_PAL
static void before_init_pal() {
    fprintf(stderr, "[TRW] running the PAL ROM\n");
    trw::set_game_version(trw::GameVersion::PAL);
    register_trw_overlays_pal();
}
#endif

namespace trw {
    void apply_theme(); // theme.cpp
}

static const std::string program_name = "PaxDino: Rage Wars Recomp";
static const std::u8string program_id = u8"trwrecomp";
static const std::string version_string = "0.1.14";

template <typename... Ts>
[[noreturn]] static void exit_error(const char* fmt, Ts... args) {
    char buf[1024];
    std::snprintf(buf, sizeof(buf), fmt, args...);
    fprintf(stderr, "%s\n", buf);
    ultramodern::error_handling::message_box(buf);
    ultramodern::error_handling::quick_exit(__FILE__, __LINE__, __FUNCTION__);
}

// The graphics device lost (lib-patches/plume/0001): the driver reset or the
// GPU went away. Nothing can be drawn any more, and carrying on only crashes
// at the next thing the renderer makes, so say what happened and close.
static const char* device_lost_reason(uint32_t code) {
    switch (code) {
        case 0x887A0005: return "device removed";
        case 0x887A0006: return "the GPU stopped responding (hung)";
        case 0x887A0007: return "the driver reset the GPU";
        case 0x887A0020: return "a driver internal error";
        case 0x887A0001: return "an invalid call";
        case 0xFFFFFFFC: return "device lost";
        default: return "unknown";
    }
}

static void on_graphics_device_lost(const char* api, uint32_t code, uint32_t reason) {
    // Vulkan has no reason to give (0): left out then.
    char details[160];
    if (reason != 0) {
        std::snprintf(details, sizeof(details), "%s error 0x%08X: %s; reason 0x%08X: %s",
            api, code, device_lost_reason(code), reason, device_lost_reason(reason));
    }
    else {
        std::snprintf(details, sizeof(details), "%s error 0x%08X: %s", api, code, device_lost_reason(code));
    }
    char buf[1024];
    std::snprintf(buf, sizeof(buf),
        "The graphics driver stopped responding, so PaxDino has to close.\n\n"
        "Try updating your graphics driver. On a laptop with two GPUs, set PaxDino to run on the faster one "
        "(Windows: Settings > System > Display > Graphics). You can also try the other Graphics API in Settings > Graphics.\n\n"
        "(%s)", details);
    exit_error("%s", buf);
}

// --- RSP microcode dispatch -------------------------------------------
// Returning nullptr is the documented "not implemented" signal
// (recomp::rsp::callbacks_t::get_rsp_microcode_t's doc comment) --
// ultramodern prints the task type to stderr and exits rather than running
// with garbage microcode.
#ifdef TRW_HAS_RSP_AUDIO
// rsp/aspMain.cpp, generated by RSPRecomp from aspMain.us.toml. Graphics
// tasks (Acclaim's F3DEX2 / L3DEX2) are handled by RT64's own HLE.
RspExitReason aspMain(uint8_t* rdram, uint32_t ucode_addr);
#endif

static RspUcodeFunc* get_rsp_microcode(const OSTask* task) {
    switch (task->t.type) {
#ifdef TRW_HAS_RSP_AUDIO
    case M_AUDTASK:
        return aspMain;
#endif
    default:
        fprintf(stderr, "No RSP microcode registered for task type %" PRIu32 ".\n", task->t.type);
        return nullptr;
    }
}

// --- Graphics / windowing -----------------------------------------------

// recompui's own code (ui_state.cpp) declares this as `extern SDL_Window*
// window;` and reads it directly -- not `static`, needs external linkage.
SDL_Window* window = nullptr;

// DS4Windows reads a PlayStation controller itself and shows it to games as
// an Xbox 360 controller. With it running, SDL's own PlayStation driver
// opening the same controller crashed the game on launch (issue 7), unless
// HidHide hid the real one. So while DS4Windows runs, SDL sees PlayStation
// controllers through Windows' generic path instead (no crash; the
// DS4Windows Xbox controller is the one to play with anyway). Setting
// SDL_JOYSTICK_HIDAPI_PS4 / _PS5 in the environment still wins.
static void avoid_ds4windows_conflict() {
#ifdef _WIN32
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return;
    }
    bool running = false;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Process32FirstW(snapshot, &entry); more && !running; more = Process32NextW(snapshot, &entry)) {
        running = _wcsicmp(entry.szExeFile, L"DS4Windows.exe") == 0;
    }
    CloseHandle(snapshot);
    if (running) {
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS4, "0");
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5, "0");
        fprintf(stderr, "[TRW] DS4Windows is running: SDL's PlayStation driver is off\n");
    }
#endif
}

static ultramodern::gfx_callbacks_t::gfx_data_t create_gfx() {

    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    // Windows: work in the screen's real pixels. Without this, at a display
    // scale above 100% Windows stretches the window while the renderer's
    // swap chain is sized in real pixels, and the picture can come out
    // bigger than the screen and cropped (seen on a 4K TV).
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    avoid_ds4windows_conflict();

    // The community controller list (assets/gamecontrollerdb.txt, from
    // SDL_GameControllerDB), for pads SDL doesn't know itself (the 8BitDo
    // Ultimate 2C in its DirectInput mode): only pads SDL knows are used.
    // Given before SDL starts, so the pads already connected are announced
    // as controllers; added after, they weren't, and went unused.
    std::string controller_db = "assets/gamecontrollerdb.txt";
    if (char* base = SDL_GetBasePath()) {
        std::string beside = std::string(base) + controller_db;
        SDL_free(base);
        if (std::filesystem::exists(beside)) {
            controller_db = beside;
        }
    }
#if defined(__ANDROID__)
    // Android: without the list's Xbox entries (Microsoft's vendor id). Its Android entries for
    // the Xbox Series controller disagree about which axes are the triggers and the right stick,
    // and a wired one on a Moto G60 got one with a trigger on a right-stick axis: remapping
    // caught the wrong input and the camera (right stick) drifted. SDL's own mapping, or the
    // one it builds from Android's standard gamepad axes, is right for Xbox pads.
    {
        // Read with SDL: on Android assets/ is inside the APK, which std::ifstream can't open.
        std::string text;
        if (SDL_RWops* rw = SDL_RWFromFile(controller_db.c_str(), "rb")) {
            const Sint64 size = SDL_RWsize(rw);
            if (size > 0) {
                text.resize((size_t)size);
                text.resize(SDL_RWread(rw, text.data(), 1, (size_t)size));
            }
            SDL_RWclose(rw);
        }
        std::istringstream in(text);
        // Written to the app's storage (the working folder), by its full path: SDL looks for a
        // relative one inside the APK.
        std::error_code cwd_ec;
        const std::string filtered = (std::filesystem::current_path(cwd_ec) / "gamecontrollerdb-android.txt").string();
        std::ofstream out(filtered, std::ios::trunc);
        if (!text.empty() && out) {
            std::string line;
            int dropped = 0;
            while (std::getline(in, line)) {
                const bool android = line.find("platform:Android") != std::string::npos;
                const bool microsoft = line.size() > 12 && line.compare(8, 4, "5e04") == 0;
                if (android && microsoft) {
                    dropped++;
                    continue;
                }
                out << line << '\n';
            }
            out.close();
            controller_db = filtered;
            fprintf(stderr, "[TRW] controller list: %d Android Xbox entries left to SDL\n", dropped);
        }
    }
#endif
    SDL_SetHint(SDL_HINT_GAMECONTROLLERCONFIG_FILE, controller_db.c_str());

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK | SDL_INIT_HAPTIC) != 0) {
        exit_error("Failed to initialize SDL2: %s", SDL_GetError());
    }
    fprintf(stderr, "[TRW] controller mappings from %s: %d known in all\n", controller_db.c_str(), SDL_GameControllerNumMappings());
    // What SDL finds, for when a controller isn't picked up: only those
    // it takes as game controllers are used.
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        char guid[64];
        SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i), guid, sizeof(guid));
        const char* name = SDL_JoystickNameForIndex(i);
        fprintf(stderr, "[TRW] joystick %d: %s (%s)%s\n", i, name != nullptr ? name : "?", guid,
            SDL_IsGameController(i) ? "" : " - not a known game controller, not used");
    }
    trw::controls::init();

    return {};
}

// The window/taskbar icon, from icons/app.png (embedded as icon_bytes, decoded
// with the stb_image that RT64 already links in). The .exe's own icon comes
// from icons/app.rc on Windows.
static void set_window_icon(SDL_Window* window) {
#if defined(TRW_HAS_APP_ICON)
    int width, height, channels;
    stbi_uc* pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(icon_bytes), (int)icon_bytes_size, &width, &height, &channels, 4);
    if (pixels == nullptr) {
        return;
    }
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(pixels, width, height, 32, width * 4, SDL_PIXELFORMAT_RGBA32);
    if (surface != nullptr) {
        SDL_SetWindowIcon(window, surface);
        SDL_FreeSurface(surface);
    }
    stbi_image_free(pixels);
#else
    (void)window;
#endif
}

static ultramodern::renderer::WindowHandle create_window(ultramodern::gfx_callbacks_t::gfx_data_t) {

    uint32_t flags = SDL_WINDOW_RESIZABLE;
#if defined(__APPLE__)
    flags |= SDL_WINDOW_METAL;
#elif defined(RT64_SDL_WINDOW_VULKAN) || defined(__ANDROID__)
    // Linux (see CMakeLists.txt) and Android -- Windows uses plume's D3D12
    // backend instead, which doesn't need an SDL window flag (it talks to the
    // GPU through the raw HWND returned below). On Android the flag matters
    // too: without it SDL connects an EGL surface to the window, after which
    // Vulkan can't create its own.
    flags |= SDL_WINDOW_VULKAN;
#endif
#if defined(__ANDROID__)
    // Always fullscreen on Android: SDL then hides the system bars.
    flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
#endif

    // 16:9, two thirds of the screen's height (in real pixels, so not tiny
    // on a 4K screen), at least 1280 x 720 where that fits.
    int window_w = 1280, window_h = 720;
    SDL_Rect usable;
    if (SDL_GetDisplayUsableBounds(0, &usable) == 0 && usable.h > 0) {
        window_h = std::max(720, usable.h * 2 / 3);
        window_w = window_h * 16 / 9;
        if (window_w > usable.w * 9 / 10) {
            window_w = usable.w * 9 / 10;
            window_h = window_w * 9 / 16;
        }
    }
    window = SDL_CreateWindow(program_name.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, window_w, window_h, flags);
    if (window == nullptr) {
        exit_error("Failed to create window: %s", SDL_GetError());
    }
    set_window_icon(window);
    // In front, with the keyboard: Windows can leave a new window behind
    // others (Explorer's) when another had the focus meanwhile; the hint
    // makes SDL take it.
    SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW, "1");
    SDL_RaiseWindow(window);

#if defined(_WIN32)
    SDL_SysWMinfo wm_info;
    SDL_VERSION(&wm_info.version);
    if (!SDL_GetWindowWMInfo(window, &wm_info)) {
        exit_error("Failed to get window info: %s", SDL_GetError());
    }
    return ultramodern::renderer::WindowHandle{ wm_info.info.win.window, GetCurrentThreadId() };
#elif defined(__linux__) || defined(__ANDROID__)
    return ultramodern::renderer::WindowHandle{ window };
#else
    static_assert(false && "Only Linux and Windows are set up in this file so far.");
#endif
}

void trw_place_early_text(uint8_t* rdram, uint32_t dl_address); // src/game/widescreen.cpp
void trw_own_view(uint8_t* rdram, uint32_t dl_address, int view); // src/game/own_view.cpp

// The renderer, with each display list's frame tagged for the view turning
// (trw::controls::display_list_sent) and a match frame's early text put at
// its end (trw_place_early_text), just before it's processed.
class TrwRendererContext : public ultramodern::renderer::RendererContext {
public:
    explicit TrwRendererContext(std::unique_ptr<ultramodern::renderer::RendererContext> inner) : inner(std::move(inner)) {}
    bool valid() override { return inner->valid(); }
    ultramodern::renderer::SetupResult get_setup_result() const override { return inner->get_setup_result(); }
    ultramodern::renderer::GraphicsApi get_chosen_api() const override { return inner->get_chosen_api(); }
    bool update_config(const ultramodern::renderer::GraphicsConfig& old_config, const ultramodern::renderer::GraphicsConfig& new_config) override {
        return inner->update_config(old_config, new_config);
    }
    void enable_instant_present() override { inner->enable_instant_present(); }
    void send_dl(const OSTask* task) override {
        trw::controls::display_list_sent((uint32_t)task->t.data_ptr);
        trw_place_early_text(trw::controls::rdram, (uint32_t)task->t.data_ptr);
        // Netplay: only this PC's player's view, full screen.
        if (trw::netplay::active()) {
            trw_own_view(trw::controls::rdram, (uint32_t)task->t.data_ptr, trw::netplay::local_port());
        }
        inner->send_dl(task);
    }
    void send_dummy_workload(uint32_t fb_address) override { inner->send_dummy_workload(fb_address); }
    void update_screen() override {
        // Netplay waiting for the other player: the last frame again, with
        // the message over it (the game sends none of its own meanwhile).
        auto* rt64 = trw::netplay::screen_held() ? dynamic_cast<recompui::renderer::RT64Context*>(inner.get()) : nullptr;
        if (rt64 != nullptr) {
            rt64->update_screen_held();
        }
        else {
            inner->update_screen();
        }
    }
    void shutdown() override { inner->shutdown(); }
    uint32_t get_display_framerate() const override { return inner->get_display_framerate(); }
    float get_resolution_scale() const override { return inner->get_resolution_scale(); }
private:
    std::unique_ptr<ultramodern::renderer::RendererContext> inner;
};

// Set by launcher_update (render thread); done in update_gfx (main thread,
// the window's own).
static std::atomic_bool bring_to_front_requested = false;

static void bring_window_to_front() {
#ifdef _WIN32
    if (window == nullptr) {
        return;
    }
    SDL_SysWMinfo wm_info;
    SDL_VERSION(&wm_info.version);
    if (SDL_GetWindowWMInfo(window, &wm_info)) {
        HWND hwnd = wm_info.info.win.window;
        HWND front = GetForegroundWindow();
        DWORD front_thread = front != nullptr ? GetWindowThreadProcessId(front, nullptr) : 0;
        DWORD own_thread = GetCurrentThreadId();
        bool attached = front_thread != 0 && front_thread != own_thread && AttachThreadInput(front_thread, own_thread, TRUE);
        BringWindowToTop(hwnd);
        SetForegroundWindow(hwnd);
        if (attached) {
            AttachThreadInput(front_thread, own_thread, FALSE);
        }
    }
#endif
}

static void update_gfx(void*) {
    if (bring_to_front_requested.exchange(false)) {
        bring_window_to_front();
    }
    // poll_inputs() only reads already-buffered SDL state (SDL_GetKeyboardState,
    // etc.) -- it never calls SDL_PollEvent, so it never pumps the window's
    // message queue. That's handle_events()'s job (see recompinput's
    // input_events.cpp): without calling it here, the window's message loop
    // is never serviced, and Windows marks it "Not Responding" even though
    // nothing has actually crashed or deadlocked. poll_inputs() is already
    // correctly wired as the ultramodern input_callbacks_t::poll_input
    // callback and doesn't need to run again from here too.
    recompinput::handle_events();
}

// --- Audio ----------------------------------------------------------------
// Push-based playback: queue whatever the game hands us, report how much is
// still queued. SDL converts from the game's sample rate to the device's.

static SDL_AudioDeviceID audio_device = 0;
static std::mutex audio_mutex;
static constexpr uint32_t audio_channels = 2;
static uint32_t game_frequency = 44100;

// Extra audio the game is told it still needs to generate, beyond what's
// actually queued. The game sizes each audio task from osAiGetLength, so
// without this margin a late audio thread wakeup (they're host threads here,
// not hardware interrupts) lets the queue run dry for a moment: crackle.
static constexpr uint32_t audio_headroom_vis = 2;

// Latency cap. Nothing drains a surplus on its own: when the game delivers a
// burst faster than real time (e.g. skipping a cutscene), the extra stays
// queued and every sound after it plays late by that much. Above the soft
// cap incoming chunks are dropped until it's back under (a small surplus
// drains without a gap); above the hard cap the queue is cleared at once.
static constexpr uint32_t audio_soft_cap_ms = 200;
static constexpr uint32_t audio_hard_cap_ms = 500;

// How much audio the game keeps queued, in retraces' worth: two to start
// with (about 33 ms), one more each time the queue runs dry while the game
// is making sound (a slow PC, or a heavy scene holding the game up for a
// moment: a crackle), up to six (100 ms); one less after each minute
// without running dry, so a one-off hitch doesn't keep the latency up.
static std::atomic<uint32_t> audio_target_vis{ 2 };
static constexpr uint32_t audio_max_target_vis = 6;

static bool open_audio_device(uint32_t frequency) {
    std::lock_guard<std::mutex> lock(audio_mutex);

    if (audio_device != 0) {
        SDL_CloseAudioDevice(audio_device);
        audio_device = 0;
    }

    SDL_AudioSpec desired{};
    desired.freq = static_cast<int>(frequency);
    desired.format = AUDIO_F32SYS;
    desired.channels = static_cast<Uint8>(audio_channels);
    desired.samples = 512;

    // No allowed changes: SDL resamples to whatever the device runs at, so
    // queued audio is always in the game's own rate.
    audio_device = SDL_OpenAudioDevice(nullptr, 0, &desired, nullptr, 0);
    game_frequency = frequency;
    if (audio_device == 0) {
        fprintf(stderr, "Failed to open audio device: %s (continuing without sound)\n", SDL_GetError());
        return false;
    }

    SDL_PauseAudioDevice(audio_device, 0);
    return true;
}

// Audio queued while there's no audio device, and polls answered "not full"
// since audio was last queued, for trw_osAiGetStatus below.
static std::atomic<int> ai_polls_without_audio{ 0 };
static std::atomic<uint64_t> virtual_ai_queued_frames{ 0 };
static std::chrono::steady_clock::time_point virtual_ai_start = std::chrono::steady_clock::now();

// Netplay: a stall (waiting for the other player's input) stops the game's
// sound, and the speakers would cut off mid-sound and start again with a
// click. The last few milliseconds of each chunk are held back; if the queue
// is about to run dry while netplay waits (trw_audio_waiting), they go out
// fading to silence, and the sound after fades back in.
static constexpr size_t kFadeMs = 8;
static std::vector<float> held_tail;
static bool faded_out = false;

extern "C" void trw_audio_waiting() {
    if (audio_device == 0) {
        return;
    }
    std::lock_guard<std::mutex> lock(audio_mutex);
    const size_t bytes_per_ms = game_frequency * audio_channels * sizeof(float) / 1000;
    if (held_tail.empty() || SDL_GetQueuedAudioSize(audio_device) > 3 * bytes_per_ms) {
        return;
    }
    size_t frames = held_tail.size() / audio_channels;
    for (size_t i = 0; i < frames; i++) {
        float gain = 1.0f - (float)(i + 1) / (float)frames;
        for (int c = 0; c < audio_channels; c++) {
            held_tail[i * audio_channels + c] *= gain;
        }
    }
    SDL_QueueAudio(audio_device, held_tail.data(), static_cast<Uint32>(held_tail.size() * sizeof(float)));
    held_tail.clear();
    faded_out = true;
}

static void queue_samples(int16_t* audio_data, size_t sample_count) {
    ai_polls_without_audio = 0;
    if (audio_device == 0) {
        virtual_ai_queued_frames += sample_count / audio_channels;
        return;
    }

    // Each stereo frame is one 32-bit word in RDRAM, which is stored
    // word-swapped, so the two 16-bit halves read back right-then-left.
    static std::vector<float> buffer;
    buffer.resize(sample_count);
    float scale = static_cast<float>(recompui::config::sound::get_main_volume() / 100.0) / 32768.0f;
    for (size_t i = 0; i + 1 < sample_count; i += 2) {
        buffer[i + 0] = audio_data[i + 1] * scale;
        buffer[i + 1] = audio_data[i + 0] * scale;
    }

    // Custom Music (src/main/custom_music.cpp) plays on top, mixed into
    // what's actually queued (a dropped buffer mustn't move it on).
    auto queue = [&] {
        trw::music::mix(buffer.data(), sample_count / 2, game_frequency, scale * 32768.0f);
        if (!ultramodern::is_deterministic()) {
            SDL_QueueAudio(audio_device, buffer.data(), static_cast<Uint32>(sample_count * sizeof(float)));
            return;
        }
        // Netplay: back in after a fade out, then the last kFadeMs held back.
        size_t fade_frames = game_frequency * kFadeMs / 1000;
        if (faded_out) {
            size_t frames = std::min(fade_frames, sample_count / audio_channels);
            for (size_t i = 0; i < frames; i++) {
                float gain = (float)(i + 1) / (float)(frames + 1);
                for (int c = 0; c < audio_channels; c++) {
                    buffer[i * audio_channels + c] *= gain;
                }
            }
            faded_out = false;
        }
        static std::vector<float> joined;
        joined.assign(held_tail.begin(), held_tail.end());
        joined.insert(joined.end(), buffer.begin(), buffer.begin() + sample_count);
        size_t keep = std::min(joined.size(), fade_frames * audio_channels);
        held_tail.assign(joined.end() - keep, joined.end());
        size_t out = joined.size() - keep;
        if (out > 0) {
            SDL_QueueAudio(audio_device, joined.data(), static_cast<Uint32>(out * sizeof(float)));
        }
    };

    std::lock_guard<std::mutex> lock(audio_mutex);
    const size_t bytes_per_ms = game_frequency * audio_channels * sizeof(float) / 1000;
    const size_t queued_bytes = SDL_GetQueuedAudioSize(audio_device);
    // Run dry since the last chunk (not the first chunk, nor after the game
    // went quiet for a while): keep more queued from now on.
    static auto last_queue = std::chrono::steady_clock::time_point{};
    static auto last_change = std::chrono::steady_clock::now();
    auto now = std::chrono::steady_clock::now();
    uint32_t target = audio_target_vis.load();
    if (queued_bytes == 0 && last_queue != std::chrono::steady_clock::time_point{} &&
        now - last_queue < std::chrono::milliseconds(250)) {
        if (target < audio_max_target_vis) {
            audio_target_vis = target + 1;
            fprintf(stderr, "[TRW AUDIO] ran dry: keeping %u retraces of audio queued\n", target + 1);
        }
        last_change = now;
    }
    else if (target > 2 && now - last_change > std::chrono::seconds(60)) {
        audio_target_vis = target - 1;
        last_change = now;
    }
    last_queue = now;
    if (queued_bytes > audio_hard_cap_ms * bytes_per_ms) {
        printf("[TRW AUDIO] %zu ms queued, resyncing\n", queued_bytes / bytes_per_ms);
        fflush(stdout);
        SDL_ClearQueuedAudio(audio_device);
    }
    else if (queued_bytes > audio_soft_cap_ms * bytes_per_ms) {
        return;
    }
    // Netplay (the runtime's deterministic mode): the game's time keeps step
    // with the other player's, not with the audio device, so its sound comes
    // in unevenly. Running low (under a retrace's worth), the queue is topped
    // up with silence to a cushion of four retraces or more (the target
    // above): a short gap now and then instead of crackle.
    const size_t bytes_per_vi = game_frequency / 60 * audio_channels * sizeof(float);
    if (ultramodern::is_deterministic() && queued_bytes < bytes_per_vi) {
        size_t cushion = bytes_per_vi * std::max<uint32_t>(4, audio_target_vis.load());
        size_t pad = (cushion - queued_bytes) / (audio_channels * sizeof(float)) * (audio_channels * sizeof(float));
        static std::vector<float> silence;
        silence.assign(pad / sizeof(float), 0.0f);
        SDL_QueueAudio(audio_device, silence.data(), static_cast<Uint32>(pad));
    }
    queue();
}

// The game's audio thread (0x00256C30) makes audio frames while
// osAiGetStatus() doesn't report AI_STATUS_FIFO_FULL, the way the N64's
// two-buffer AI FIFO paces it. The runtime's osAiGetStatus always returns 0,
// so the game gets its own: full once about two frames of audio are queued.
// Without an audio device, queued audio drains in real time.

static size_t queued_audio_frames() {
    if (audio_device != 0) {
        std::lock_guard<std::mutex> lock(audio_mutex);
        return SDL_GetQueuedAudioSize(audio_device) / (audio_channels * sizeof(float));
    }
    double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - virtual_ai_start).count();
    uint64_t played = (uint64_t)(elapsed * game_frequency);
    uint64_t queued = virtual_ai_queued_frames.load();
    if (played > queued) {
        // Nothing queued: restart the clock so silence doesn't build credit.
        virtual_ai_start = std::chrono::steady_clock::now();
        virtual_ai_queued_frames = 0;
        return 0;
    }
    return (size_t)(queued - played);
}

// Polls answered "not full" since audio was last queued. The audio thread
// makes frames until the FIFO is full, but a frame can come out empty (no
// sound playing, e.g. while the game is still setting up its players); then
// nothing is queued and it would spin forever at high priority, starving the
// threads that would start the sound. After two empty polls the FIFO counts
// as full, and the audio thread waits for the next retrace instead.
extern "C" void trw_osAiGetStatus(uint8_t*, recomp_context* ctx) {
    constexpr uint32_t AI_STATUS_FIFO_FULL = 0x80000000u;
    // In the runtime's deterministic mode (netplay) the game's own count:
    // how much audio it makes mustn't follow the audio device (the target
    // grows when the device runs dry, which differs between PCs).
    uint32_t target_vis = ultramodern::is_deterministic() ? 2 : audio_target_vis.load();
    size_t target_frames = game_frequency * target_vis / 60;
    // In the runtime's deterministic mode (netplay, the sync test) the queued
    // audio is its own count, played a retrace's worth each retrace, not the
    // audio device's, which drains in real time.
    size_t queued = ultramodern::is_deterministic()
        ? ultramodern::get_remaining_audio_bytes() / (audio_channels * sizeof(int16_t))
        : queued_audio_frames();
    bool full = queued >= target_frames || ai_polls_without_audio >= 2;
    if (!full) {
        ai_polls_without_audio++;
    }
    ctx->r2 = full ? AI_STATUS_FIFO_FULL : 0;
}

static size_t get_frames_remaining() {
    if (audio_device == 0) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(audio_mutex);
    size_t queued_frames = SDL_GetQueuedAudioSize(audio_device) / (audio_channels * sizeof(float));
    size_t headroom_frames = game_frequency / 60 * std::max(audio_headroom_vis, audio_target_vis.load());
    return queued_frames > headroom_frames ? queued_frames - headroom_frames : 0;
}

static void set_frequency(uint32_t frequency) {
    if (frequency != game_frequency) {
        open_audio_device(frequency);
    }
}

// --- Input ------------------------------------------------------------

// Port 1 is always plugged in. In local multiplayer, so is one port per
// assigned player; in single-player mode every controller drives player 1,
// so the other ports must stay empty or they'd mirror player 1's input.
//
// The runtime's Pak enum has no Controller Pak, so any pak is reported as a
// Rumble Pak here; that only sets "something is plugged in" in the status
// the game queries.
static ultramodern::input::connected_device_info_t get_connected_device_info(int controller_num) {
    // Netplay: a controller on each player's port, the same on every PC
    // (no paks: get_accessory, src/main/game_config.cpp).
    if (trw::netplay::active()) {
        bool player = controller_num >= 0 && controller_num < trw::netplay::players_playing();
        return ultramodern::input::connected_device_info_t{
            .connected_device = player ? ultramodern::input::Device::Controller : ultramodern::input::Device::None,
            .connected_pak = ultramodern::input::Pak::None,
        };
    }
    size_t ports = 1;
    if (!recompinput::players::is_single_player_mode()) {
        ports = std::max<size_t>(1, recompinput::players::get_number_of_assigned_players());
    }
    if (controller_num < 0 || (size_t)controller_num >= ports) {
        return ultramodern::input::connected_device_info_t{
            .connected_device = ultramodern::input::Device::None,
            .connected_pak = ultramodern::input::Pak::None,
        };
    }
    bool has_pak = trw::config::get_accessory(controller_num) != trw::config::Accessory::None;
    return ultramodern::input::connected_device_info_t{
        .connected_device = ultramodern::input::Device::Controller,
        .connected_pak = has_pak ? ultramodern::input::Pak::RumblePak : ultramodern::input::Pak::None,
    };
}

// --- Misc callbacks -----------------------------------------------------

void trw_crash_handler_thread_start(); // src/main/crash_handler.cpp

// Called on each game thread as it starts (ultramodern's _thread_func), so
// also where the thread gets its room for a crash report.
static std::string get_game_thread_name(const OSThread* t) {
    trw_crash_handler_thread_start();
    return "Game " + std::to_string(t->id);
}

// --- Game registration --------------------------------------------------
// recompui's own default launcher menu (ui_launcher.cpp) reads this exact
// global by name -- it must exist with this type for the link to succeed.
std::vector<recomp::GameEntry> supported_games = {
    {
        // XXH3_64 of the big-endian .z64 (z64 SHA-1
        // 9f8cb190831945f6f707aa8c2b20e04fa4276795). The runtime byteswaps
        // .n64/.v64 dumps before hashing, so those are accepted too.
        .rom_hash = 0x21667bf153183fa0ULL,
        .internal_name = "Turok: Rage Wars",
        .display_name = "Turok: Rage Wars",
        .game_id = u8"trw.n64.us.1.0",
        .mod_game_id = "trw",
        // The game saves to a Controller Pak; the cartridge has no save chip.
        // AllowAll is kept so the runtime still answers any probe sensibly.
        .save_type = recomp::SaveType::AllowAll,
        .thumbnail_bytes = {},
        .is_enabled = true,
        .decompression_routine = nullptr,
        .has_compressed_code = false,
        // Where the IPL3 loads the first MB (kseg0, sign-extended as the
        // MEM_* macros expect). The code itself runs at 0x00200400 through
        // the TLB; on_init_callback sets up those views.
        .entrypoint_address = (gpr)(int32_t)0x80000400u,
        .entrypoint = recomp_entrypoint,
        .thread_create_callback = trw::on_thread_create,
        .on_init_callback = trw::init_tlb_views,
        .before_init_callback = before_init_us,
    },
#ifdef TRW_HAS_PAL
    {
        // The PAL ROM (Europe: English, French, Italian; NRWX, z64 SHA-1
        // 0b54615930a55675955eef8d8a22f1dfc34d2b44). docs/PAL.md.
        .rom_hash = 0x3f955580c1b74099ULL,
        .internal_name = "Turok: Rage Wars",
        .display_name = "Turok: Rage Wars (PAL)",
        .game_id = u8"trw.n64.pal",
        // Its own ID: a mod is made against one ROM's code (every address
        // differs), so a US mod must never load here.
        .mod_game_id = "trw.pal",
        .save_type = recomp::SaveType::AllowAll,
        .thumbnail_bytes = {},
        .is_enabled = true,
        .decompression_routine = nullptr,
        .has_compressed_code = false,
        .entrypoint_address = (gpr)(int32_t)0x80000400u,
        .entrypoint = recomp_entrypoint_pal,
        .thread_create_callback = trw::on_thread_create,
        .on_init_callback = trw::init_tlb_views,
        .before_init_callback = before_init_pal,
    },
#endif
};

// --- Which ROM -----------------------------------------------------------------
// The launcher starts one game: the one whose ROM was loaded last
// (rom_choice.txt in the data folder holds its game id), else the one there is
// a ROM for, else the US one.
static std::filesystem::path rom_choice_path() {
    return recompui::file::get_app_folder_path() / "rom_choice.txt";
}

// Whether the game's ROM is kept in the data folder (Load ROM put it there
// checked). recomp::is_rom_valid says the same, but only once the runtime has
// started; netplay's version is set before that.
static bool rom_stored(const recomp::GameEntry& game) {
    std::error_code ec;
    return std::filesystem::exists(recompui::file::get_app_folder_path() / game.stored_filename(), ec);
}

static const recomp::GameEntry& active_game() {
    std::ifstream in(rom_choice_path());
    std::string chosen;
    std::getline(in, chosen);
    for (const auto& game : supported_games) {
        if (std::string(game.game_id.begin(), game.game_id.end()) == chosen && rom_stored(game)) {
            return game;
        }
    }
    for (const auto& game : supported_games) {
        if (rom_stored(game)) {
            return game;
        }
    }
    return supported_games[0];
}

// Load ROM and --rom: the file against each game; the first that takes it
// becomes the one the launcher starts.
static recomp::RomValidationError select_any_rom(const std::filesystem::path& path, std::u8string& game_id, std::string& mod_game_id) {
    recomp::RomValidationError first = recomp::RomValidationError::OtherError;
    for (size_t i = 0; i < supported_games.size(); i++) {
        recomp::RomValidationError e = recomp::select_rom(path, supported_games[i].game_id);
        if (e == recomp::RomValidationError::Good) {
            game_id = supported_games[i].game_id;
            mod_game_id = supported_games[i].mod_game_id;
            std::ofstream(rom_choice_path()) << std::string(game_id.begin(), game_id.end()) << "\n";
            trw::netplay::set_rom(i == 0 ? "" : "PAL");
            return e;
        }
        // The US entry's answer (another version, another game) is the one to give.
        if (i == 0) {
            first = e;
        }
    }
    return first;
}

// std::terminate (any uncaught C++ exception, on any thread -- recomp::start
// spawns several) leads straight into ucrtbase's fail-fast abort path, which
// tears the process down without running atexit handlers or flushing stdio
// buffers. That's why redirected runs (`... > run_output.txt 2>&1`) have
// been showing up empty even when something threw and printed nothing --
// this handler force-flushes and prints the exception's own message first
// so it actually survives redirection.
[[noreturn]] static void report_unhandled_exception_and_abort() {
    if (std::exception_ptr eptr = std::current_exception()) {
        try {
            std::rethrow_exception(eptr);
        } catch (const std::exception& e) {
            fprintf(stderr, "UNHANDLED EXCEPTION: %s\n", e.what());
        } catch (...) {
            fprintf(stderr, "UNHANDLED EXCEPTION: (unrecognized exception type)\n");
        }
    } else {
        fprintf(stderr, "std::terminate() called with no active exception.\n");
    }
    fflush(stdout);
    fflush(stderr);
    std::abort();
}

// --- Launcher menu --------------------------------------------------------
// recompui's default options, with Netplay after Start Game and Add to Steam
// and About before Exit; Controls and Mods are left to their tabs in Settings, so the
// menu isn't crowded.
namespace {
    // Add to Steam closes Steam first when it's running, which takes a few
    // seconds: that runs on its own thread, and the launcher's update callback
    // shows the outcome.
    enum class SteamJob { Idle, Running, Done };
    std::atomic<SteamJob> steam_job{ SteamJob::Idle };
    std::mutex steam_job_mutex;
    trw::steam::Result steam_job_result;

    void show_steam_result(const trw::steam::Result& result) {
        if (!result.ok) {
            recompui::open_info_prompt("Add to Steam", result.error, "OK", nullptr);
            return;
        }
        recompui::open_choice_prompt(
            "Add to Steam",
            std::string(result.added ? "PaxDino was added to your Steam library" : "PaxDino's Steam shortcut was updated") +
                " as a non-Steam game" + (result.art > 0 ? ", with its artwork" : "") + ". Open Steam now?",
            "Open Steam", "Not now",
            [] { trw::steam::open_steam(); }, nullptr,
            recompui::ButtonStyle::Success, recompui::ButtonStyle::Tertiary, false);
    }

    // About: who made PaxDino, with a link to their GitHub, and the credits
    // (the README's, shorter; PromptFont asks for its line as written). Plain
    // text: the prompt shows markup as written.
    void on_about() {
        recompui::open_choice_prompt(
            "About PaxDino",
            "PaxDino " + version_string + " by wootbeer. A PC port of Turok: Rage Wars. "
            "Built with N64Recomp and N64ModernRuntime by Mr-Wiseguy and contributors, "
            "RT64 by Dario and contributors, and RecompFrontend by the N64Recomp contributors. "
            "Also uses SDL, RmlUi, SDL_GameControllerDB, dr_libs by David Reid, stb_vorbis by Sean Barrett, "
            "Timothy Lottes' CRT shader and LCD3x by Gigaherz. Rice texture packs after RT64, GlideN64 and Rice Video. "
            "PromptFont by Yukari \"Shinmera\" Hafner, available at https://shinmera.com/promptfont. "
            "Turok: Rage Wars belongs to its rights holders. PaxDino isn't connected with them, "
            "and needs your own copy of the game.",
            "wootbeer on GitHub", "Close",
            [] { SDL_OpenURL("https://github.com/wootbeer"); }, nullptr,
            recompui::ButtonStyle::Primary, recompui::ButtonStyle::Tertiary, false);
    }

    void add_to_steam(trw::steam::Location location, bool close_first) {
        steam_job = SteamJob::Running;
        std::thread([location, close_first] {
            trw::steam::Result result;
            if (close_first && !trw::steam::close_steam_and_wait(20)) {
                result.error = "Steam didn't close. Close it yourself (Steam > Exit) and try again.";
            }
            else {
                result = trw::steam::add_shortcut(location);
            }
            {
                std::lock_guard lock{ steam_job_mutex };
                steam_job_result = result;
            }
            steam_job = SteamJob::Done;
        }).detach();
    }

    void on_add_to_steam() {
        if (steam_job != SteamJob::Idle) {
            return;
        }
        if (trw::steam::started_from_steam()) {
            recompui::open_info_prompt("Add to Steam", "PaxDino was started from Steam, so it's in your library already.", "OK", nullptr);
            return;
        }
        std::optional<trw::steam::Location> location = trw::steam::locate();
        if (!location) {
            recompui::open_info_prompt("Add to Steam", "Steam wasn't found on this computer.", "OK", nullptr);
            return;
        }
        if (trw::steam::steam_running()) {
            recompui::open_choice_prompt(
                "Add to Steam",
                "Steam has to be closed while the game is added (it rewrites its list of games when it exits). "
                "Close Steam now? It can be opened again afterwards.",
                "Close Steam", "Cancel",
                [location] {
                    recompui::open_notification("Add to Steam", "Closing Steam...");
                    add_to_steam(*location, true);
                }, nullptr,
                recompui::ButtonStyle::Success, recompui::ButtonStyle::Tertiary, false);
            return;
        }
        add_to_steam(*location, false);
    }

    void launcher_init(recompui::LauncherMenu* menu) {
        trw::launcher_art::init(menu);
        // PAXDINO_NETPLAY's session began before the UI was up.
        if (trw::netplay::active()) {
            trw::online_menu::use_session_menu();
        }
        trw::crosshair::queue_previews(); // the Crosshair option's pictures
        const recomp::GameEntry& game = active_game();
        recompui::set_rom_selector(select_any_rom);
        recompui::GameOptionsMenu* options = menu->init_game_options_menu(
            game.game_id, game.mod_game_id, game.display_name, game.thumbnail_bytes, recompui::GameOptionsMenuLayout::Center);
        // Lower than the frontend's 25% from the bottom, clear of the logo,
        // and no wider than it (the highlight spans the menu): the logo
        // is 26% of the window's height (src/main/launcher_art.cpp), its
        // picture 913 x 528 with the drawing in about 90% of the width, in UI
        // units of 1080 to the window's height. Kept well inside the screen's
        // edges, which a TV may crop.
        options->set_bottom(17.0f, recompui::Unit::Percent);
        options->set_width(1080.0f * 0.26f * 913.0f / 528.0f * 0.9f, recompui::Unit::Dp);
        recompui::update_game_mod_id(game.mod_game_id);
        // Entries a little slimmer than the frontend's (16 above and below).
        auto slim = [](recompui::GameOption* option) {
            option->set_padding_top(11.0f);
            option->set_padding_bottom(11.0f);
        };
        slim(options->add_start_game_or_load_rom_option());
        // The US or the PAL ROM (the one loaded last is the one that starts).
        slim(options->add_option("Change ROM", [options] { options->change_rom(); }));
        // On Android too: the game computes the same on a phone as on a PC
        // (lib-patches/N64Recomp/0003 and N64ModernRuntime/0007, the field of
        // view in src/game/extras.cpp).
        slim(options->add_option("Netplay", [] { trw::online_menu::open(active_game().game_id); }));
        slim(options->add_settings_option());
        trw::presets::add_launcher_option(options);
#if !defined(__ANDROID__)
        slim(options->add_option("Add to Steam", on_add_to_steam));
#endif
        slim(options->add_option("About", on_about));
        slim(options->add_exit_option());
    }

    // --netplay (Leave Game in a session starts PaxDino again with it): the
    // Netplay screen, once the launcher is up.
    bool open_netplay_at_start = false;

    void launcher_update(recompui::LauncherMenu*) {
        trw::launcher_art::update();
        trw::online_menu::update();
        // In front once the launcher shows (the start can take a while, and
        // Windows hands the focus to what was clicked meanwhile). Asked of
        // the main thread: this runs on the render thread, and the window
        // calls wait for the main thread, which can be waiting on this one
        // (PaxDino froze at the launcher now and then: STATUS round 202).
        static int frames_to_front = 10;
        if (frames_to_front > 0 && --frames_to_front == 0) {
            bring_to_front_requested = true;
        }
        static int frames_to_netplay = 30;
        if (open_netplay_at_start && --frames_to_netplay <= 0) {
            open_netplay_at_start = false;
            const trw::cli::Options& cli = trw::cli::options();
            if (!cli.join.empty()) {
                trw::online_menu::open_and_join(active_game().game_id, cli.join);
            }
            else if (cli.host) {
                trw::online_menu::open_and_host(active_game().game_id);
            }
            else {
                trw::online_menu::open(active_game().game_id);
            }
        }
        // --boot: the game at once (the launcher only shows for a frame).
        static bool booted = false;
        if (!booted && trw::cli::options().boot) {
            booted = true;
            if (recomp::is_rom_valid(active_game().game_id)) {
                recomp::start_game(active_game().game_id, {});
                recompui::hide_all_contexts();
            }
            else {
                recompui::open_info_prompt("Start Game", "There's no ROM yet: pick Load ROM, or start with --rom FILE.", "OK", nullptr);
            }
        }
        // PAXDINO_AUTOSTART (for testing): Start Game by itself, a second
        // after the launcher is up.
        static int frames_up = 0;
        if (frames_up >= 0 && std::getenv("PAXDINO_AUTOSTART") != nullptr && recomp::is_rom_valid(active_game().game_id) &&
            ++frames_up > 60) {
            frames_up = -1;
            recomp::start_game(active_game().game_id, {});
            recompui::hide_all_contexts();
        }
        // Local Multiplayer: last launch's players, once their controllers
        // are connected.
        static bool players_restored = false;
        if (!players_restored && trw::config::get_local_multiplayer()) {
            players_restored = trw::config::restore_player_assignment();
        }
        if (steam_job == SteamJob::Done) {
            trw::steam::Result result;
            {
                std::lock_guard lock{ steam_job_mutex };
                result = steam_job_result;
            }
            steam_job = SteamJob::Idle;
            show_steam_result(result);
        }
    }
}

// The folder the game was started from, for a relative --rom path: on
// Windows, main moves to the game's own folder first.
static std::filesystem::path started_in;

int main(int argc, char** argv) {
#if defined(__ANDROID__)
    // Logs to logcat and log.txt, the renderer's window after a trip to the
    // background, and the app's storage as the working directory
    // (src/android/android_startup.cpp).
    trw::android::startup();
#endif
    {
        std::error_code ec;
        started_in = std::filesystem::current_path(ec);
#if defined(__linux__)
        // The AppImage's AppRun moves to its own folder first; OWD is the
        // folder it was started from.
        if (const char* owd = std::getenv("OWD"); std::getenv("APPIMAGE") != nullptr && owd != nullptr && owd[0] != '\0') {
            started_in = owd;
        }
#endif
    }
#ifdef _WIN32
    // The game's own folder: it loads assets\ from the working folder and
    // writes its logs there, and a ROM dragged onto PaxDino.exe (or a
    // shortcut's "Start in") can start it elsewhere (System32, the ROM's
    // folder), where it couldn't find them and closed.
    {
        wchar_t exe[MAX_PATH * 4];
        DWORD length = GetModuleFileNameW(nullptr, exe, (DWORD)std::size(exe));
        if (length > 0 && length < std::size(exe)) {
            std::error_code ec;
            std::filesystem::current_path(std::filesystem::path(std::wstring(exe, length)).parent_path(), ec);
        }
    }
    // Release builds have no console, so the runtime's error messages (e.g.
    // "Failed to find function", unhandled exception text) would be lost.
    // Keep them in trw_log.txt next to crash_log.txt.
    if (GetConsoleWindow() == nullptr) {
        // Emptied once, then both opened to append: each has its own place
        // in the file, and with "w" for one, its lines landed over the
        // other's (garbled logs, issue 7).
        // If the log can't be opened (another PaxDino still has it, a folder
        // that can't be written), the streams go to NUL instead: freopen
        // closes them first, and writing to a closed one is an invalid
        // parameter, which closed the game with no report at all.
        if (FILE* log = std::fopen("trw_log.txt", "w")) {
            std::fclose(log);
        }
        if (freopen("trw_log.txt", "a", stderr) == nullptr) {
            freopen("NUL", "w", stderr);
        }
        setvbuf(stderr, nullptr, _IONBF, 0);
        if (freopen("trw_log.txt", "a", stdout) == nullptr) {
            freopen("NUL", "w", stdout);
        }
        // Unbuffered too: lines the libraries print (a controller added,
        // say) aren't lost if the game dies right after.
        setvbuf(stdout, nullptr, _IONBF, 0);
    }
#endif
    std::set_terminate(report_unhandled_exception_and_abort);
#ifdef _WIN32
    // The arguments as UTF-8: Windows hands main() them in the ANSI code
    // page, where a --rom path with other letters (C:\Users\José) doesn't
    // survive. The rest of the program takes paths as UTF-8.
    static std::vector<std::string> utf8_arguments;
    static std::vector<char*> utf8_argv;
    int wide_argc = 0;
    if (LPWSTR* wide_argv = CommandLineToArgvW(GetCommandLineW(), &wide_argc)) {
        for (int i = 0; i < wide_argc; i++) {
            int size = WideCharToMultiByte(CP_UTF8, 0, wide_argv[i], -1, nullptr, 0, nullptr, nullptr);
            std::string argument(size > 1 ? size - 1 : 0, '\0');
            if (size > 1) {
                WideCharToMultiByte(CP_UTF8, 0, wide_argv[i], -1, argument.data(), size, nullptr, nullptr);
            }
            utf8_arguments.push_back(std::move(argument));
        }
        LocalFree(wide_argv);
        for (std::string& argument : utf8_arguments) {
            utf8_argv.push_back(argument.data());
        }
        utf8_argv.push_back(nullptr);
        argc = wide_argc;
        argv = utf8_argv.data();
    }
#endif
    {
        std::string error;
        if (!trw::cli::parse(argc, argv, error)) {
            trw::cli::tell(program_name, error + "\n(--help lists them)");
            return 2;
        }
        open_netplay_at_start = trw::cli::options().netplay || trw::cli::options().host || !trw::cli::options().join.empty();
    }

    // The menus are built from assets\; without it the game aborted as the
    // window opened (PaxDino.exe run from inside the zip, or copied out on
    // its own).
    {
        std::error_code ec;
        if (!std::filesystem::is_directory("assets", ec)) {
            trw::cli::tell(program_name, "PaxDino can't find its assets folder. Unzip the whole download into one folder and run PaxDino from there.");
            return 1;
        }
    }

    recomp::Version project_version{};
    if (!recomp::Version::from_string(version_string, project_version)) {
        fprintf(stderr, "Invalid version string: %s\n", version_string.c_str());
        return EXIT_FAILURE;
    }

    register_trw_overlays();
    trw::apply_theme();

    // The sync test (src/game/sync_test.cpp) runs the game in the runtime's
    // deterministic mode (lib-patches/N64ModernRuntime/0004).
    if (const char* sync = std::getenv("PAXDINO_SYNCTEST"); sync != nullptr && sync[0] != '\0') {
        ultramodern::set_deterministic(true);
    }
    // Netplay too, once a session begins (src/main/netplay.cpp).

    NFD_Init();

    recompui::programconfig::set_program_name(program_name);
    recompui::programconfig::set_program_id(program_id);
    trw::portable::choose(); // before the config folder is used

    SDL_InitSubSystem(SDL_INIT_AUDIO);
    if (!open_audio_device(game_frequency)) {
        fprintf(stderr, "Continuing without sound.\n");
    }

    // Exo 2 (SIL OFL 1.1, assets/EXO2_LICENSE.txt), a variable font covering
    // every weight the UI uses. The family name must match the one stored
    // inside the font file: recompui's generated base stylesheet sets
    // `font-family` to it, and RmlUi draws no text for a family it never
    // loaded (STATUS.md round 86).
    recompui::register_primary_font("Exo2.ttf", "Exo 2");

    recomp::register_config_path(recompui::file::get_app_folder_path());
    fprintf(stderr, "[TRW] data folder: %s (%s)\n", recompui::file::get_app_folder_path().string().c_str(), trw::portable::note().c_str());
    trw::music::create_folder(); // Custom Music's folder, beside the executable

    for (const auto& game : supported_games) {
        recomp::register_game(game);
    }

    // --rom FILE: as Load ROM (checked, then kept in the data folder).
    if (!trw::cli::options().rom.empty()) {
        const char* problem = nullptr;
        std::filesystem::path rom_path = std::filesystem::u8path(trw::cli::options().rom);
        if (rom_path.is_relative() && !started_in.empty()) {
            rom_path = started_in / rom_path;
        }
        std::u8string rom_game_id;
        std::string rom_mod_game_id;
        switch (select_any_rom(rom_path, rom_game_id, rom_mod_game_id)) {
            case recomp::RomValidationError::Good: break;
            case recomp::RomValidationError::FailedToOpen: problem = "it can't be opened"; break;
            case recomp::RomValidationError::NotARom: problem = "it isn't an N64 ROM"; break;
            case recomp::RomValidationError::IncorrectRom: problem = "it's a different game"; break;
            case recomp::RomValidationError::IncorrectVersion: problem = "it's a version PaxDino doesn't run (it runs the USA ROM and the PAL En,Fr,It one)"; break;
            default: problem = "it isn't the right ROM"; break;
        }
        if (problem != nullptr) {
            trw::cli::tell(program_name, "Can't use " + trw::cli::options().rom + ": " + problem + ".");
            return 1;
        }
        fprintf(stderr, "[TRW] ROM loaded from %s\n", trw::cli::options().rom.c_str());
    }

    recompinput::players::set_single_player_mode(true);

    // recompui::config::init_modal() (called from UIState::create_menus(),
    // itself called from inside RT64::Application::setup() on the gfx
    // thread) hard-requires recompui::config::finalize() to have already
    // run -- without it, "loaded_configs" stays false and/or the config
    // system is left in a state RT64/recompui doesn't expect, which was
    // crashing startup entirely (see STATUS.md). So the config tabs are
    // created and finalized here, before recomp::start().
    trw::controls::set_keyboard_defaults();
    trw::controls::set_controller_defaults();
    recompui::config::GeneralTabOptions general_tab_options{};
    general_tab_options.has_mouse_sensitivity = true;
    trw::config::add_general_options(recompui::config::create_general_tab(general_tab_options));
    recompui::config::set_graphics_options_after_aspect_ratio(trw::config::add_graphics_options_after_aspect_ratio);
    recompui::config::set_graphics_options_after_msaa(trw::config::add_graphics_options_after_msaa);
    trw::config::add_graphics_options(recompui::config::create_graphics_tab());
    recompui::config::create_controls_tab();
    recompui::config::create_sound_tab();
    trw::config::add_extra_tabs();
    trw::online_menu::create_netplay_tab();
    // Last on the strip.
    recompui::config::create_mods_tab();
    trw::presets::note_first_launch();
    recompui::config::finalize();
    plume::deviceLostCallback = on_graphics_device_lost;
    trw::presets::apply_first_launch();
    trw::texture_packs::register_rt64_packs();
    trw::texture_packs::apply();
#if defined(__ANDROID__)
    trw::android::load_gpu_driver();
#endif
    // The command line's: --help, then its settings for this run.
    if (trw::cli::options().help) {
        trw::cli::tell(program_name, trw::cli::help_text(program_name + " " + version_string));
        return 0;
    }
    {
        std::string error;
        if (!trw::cli::apply_settings(error)) {
            trw::cli::tell(program_name, error + "\n(--help lists them)");
            return 2;
        }
    }
    trw::controls::update_controller_profiles(recomp::get_config_path());
    trw::chat::update_profiles(recomp::get_config_path());
#if defined(__ANDROID__)
    trw::chat::update_android_profiles(recomp::get_config_path());
#endif

    // Read from the just-loaded config; takes effect on the next launch if
    // changed in the menu.
    if (trw::config::get_local_multiplayer()) {
        recompinput::players::set_single_player_mode(false);
        recompinput::playerassignment::set_commit_callback(trw::config::save_player_assignment);
    }

    recomp::rsp::callbacks_t rsp_callbacks{
        .get_rsp_microcode = get_rsp_microcode,
    };

    ultramodern::renderer::callbacks_t renderer_callbacks{
        .create_render_context = [](uint8_t* rdram, ultramodern::renderer::WindowHandle window_handle, bool developer_mode) -> std::unique_ptr<ultramodern::renderer::RendererContext> {
            auto presentation_mode = ultramodern::renderer::PresentationMode::PresentEarly;
            return std::make_unique<TrwRendererContext>(recompui::renderer::create_render_context(rdram, window_handle, presentation_mode, developer_mode));
        },
    };

    ultramodern::gfx_callbacks_t gfx_callbacks{
        .create_gfx = create_gfx,
        .create_window = create_window,
        .update_gfx = update_gfx,
    };

    ultramodern::audio_callbacks_t audio_callbacks{
        .queue_samples = queue_samples,
        .get_frames_remaining = get_frames_remaining,
        .set_frequency = set_frequency,
    };

    ultramodern::input::callbacks_t input_callbacks{
        .poll_input = trw::controls::poll_input,
        .get_input = trw::controls::get_input,
        .set_rumble = recompinput::set_rumble,
        .get_connected_device_info = get_connected_device_info,
    };

    ultramodern::events::callbacks_t events_callbacks{
        .vi_callback = recompinput::update_rumble,
        .gfx_init_callback = nullptr,
    };

    ultramodern::error_handling::callbacks_t error_handling_callbacks{
        .message_box = recompui::message_box,
    };

    ultramodern::threads::callbacks_t threads_callbacks{
        .get_game_thread_name = get_game_thread_name,
    };

#if !defined(__ANDROID__)
    // Restart in the menu (and the quit prompt). Not on Android: an app
    // can't start itself again from here, so it would only close.
    trw::restart::install();
#endif
    recompui::register_launcher_init_callback(launcher_init);
    recompui::register_launcher_update_callback(launcher_update);

    // Netplay (src/main/netplay.cpp): the game's version for the session, and
    // PAXDINO_NETPLAY's (the joiner takes the host's settings before the game
    // starts).
#ifndef TRW_BUILD_ID
#define TRW_BUILD_ID "unknown"
#endif
    // The commit too: two test builds of one version mustn't play together.
    trw::update::set_current(version_string);
    trw::netplay::set_rom(active_game().game_id == supported_games[0].game_id ? "" : "PAL");
    trw::netplay::start((version_string + " " + TRW_BUILD_ID).c_str());

    recomp::start({
        .argc = argc,
        .argv = argv,
        .project_version = project_version,
        .window_handle = {}, // created by gfx_callbacks.create_window
        .rsp_callbacks = rsp_callbacks,
        .renderer_callbacks = renderer_callbacks,
        .audio_callbacks = audio_callbacks,
        .input_callbacks = input_callbacks,
        .gfx_callbacks = gfx_callbacks,
        .events_callbacks = events_callbacks,
        .error_handling_callbacks = error_handling_callbacks,
        .threads_callbacks = threads_callbacks,
        .message_queue_control = {}, // the runtime's defaults
    });

    // A crash leaves its report instead of this, so a log ending without
    // either means the game was killed or ended in a way nothing could see.
    fprintf(stderr, "[TRW] closed normally\n");
    NFD_Quit();
    trw::netplay::shutdown();
    if (trw::online_menu::leaving_to_netplay_screen()) {
        trw::restart::start_again("--netplay"); // Leave Game: back on the Netplay screen
    }
    trw::restart::relaunch_if_requested();

    // The game's threads are never joined by the runtime and may still be
    // blocked on (or spinning over) runtime state when recomp::start
    // returns, so running static destructors/atexit handlers underneath
    // them can crash on quit -- exit directly instead (same approach as
    // other N64Recomp projects' main()).
    fflush(stdout);
    fflush(stderr);
#if defined(__ANDROID__)
    // A quit, not a crash: no "closed unexpectedly" at the next start
    // (LogFiles.java).
    std::remove("running");
    trw::android::gpu_driver_ran();
#endif
    std::_Exit(EXIT_SUCCESS);
}
