// Restart: a button in the menu's header between Quit and Close, and a
// choice in the quit prompt (lib-patches/RecompFrontend/0020). It quits as
// Quit does, and just before the process ends (main's end, or the crash
// handler's quiet exit once quitting has started) starts the game again.
// Handy after changing settings that take effect at the next start
// (Graphics API, Local Multiplayer).
//
// The new process gets no command line of its own: run with this one's,
// --graphics-api or any other setting given there would undo the change
// just made in the menu, and --host, --join, --rom or --boot would do
// their thing again. Leave Game uses start_again too, with --netplay.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>

#if defined(_WIN32)
#include <Windows.h>
#elif !defined(__ANDROID__)
#include <spawn.h>
#include <unistd.h>
extern char** environ;
#endif

#include "recompui/recompui.h"
#include "ultramodern/ultramodern.hpp"

#include "trw_restart.h"

namespace {
    std::atomic_bool requested = false;
    std::atomic_bool relaunched = false;
}

void trw::restart::install() {
    recompui::set_restart_callback([]() {
        requested = true;
        ultramodern::quit();
    });
}

void trw::restart::relaunch_if_requested() {
    if (!requested.load() || relaunched.exchange(true)) {
        return;
    }
    std::fprintf(stderr, "[TRW] restarting\n");
    start_again(nullptr);
}

void trw::restart::start_again(const char* argument) {
#if defined(_WIN32)
    // The test variables (PAXDINO_NETPLAY, PAXDINO_AUTOSTART) are for this
    // run only.
    SetEnvironmentVariableW(L"PAXDINO_NETPLAY", nullptr);
    SetEnvironmentVariableW(L"PAXDINO_AUTOSTART", nullptr);
    wchar_t exe[MAX_PATH * 4];
    DWORD length = GetModuleFileNameW(nullptr, exe, (DWORD)std::size(exe));
    if (length == 0 || length >= std::size(exe)) {
        std::fprintf(stderr, "Couldn't start the game again: no exe path\n");
        return;
    }
    std::wstring command_line = L"\"" + std::wstring(exe, length) + L"\"";
    if (argument != nullptr) {
        command_line += L" ";
        for (const char* c = argument; *c != '\0'; c++) {
            command_line += (wchar_t)(unsigned char)*c; // ASCII flags only
        }
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (CreateProcessW(exe, command_line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) {
        AllowSetForegroundWindow(process.dwProcessId); // this one has the focus: the new one may take it
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    else {
        std::fprintf(stderr, "Couldn't start the game again (error %lu)\n", GetLastError());
    }
#elif defined(__ANDROID__)
    // An app can't start itself again from native code: the game just closes.
    (void)argument;
    std::fprintf(stderr, "[TRW] starting again isn't done on Android; the game closes\n");
#else
    unsetenv("PAXDINO_NETPLAY");
    unsetenv("PAXDINO_AUTOSTART");
    // In an AppImage, the AppImage itself: this binary is in its mount,
    // which goes once this process has.
    std::string exe;
    if (const char* appimage = std::getenv("APPIMAGE"); appimage != nullptr && appimage[0] != '\0') {
        exe = appimage;
    }
    else {
        // The file itself, not /proc/self/exe: started from that, the new
        // process would be named "exe" in the task list.
        char path[4096];
        ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
        if (length <= 0) {
            std::fprintf(stderr, "Couldn't start the game again: no exe path\n");
            return;
        }
        path[length] = '\0';
        exe = path;
    }
    std::string flag = argument != nullptr ? argument : "";
    char* args[] = { exe.data(), argument != nullptr ? flag.data() : nullptr, nullptr };
    pid_t pid;
    int error = posix_spawn(&pid, exe.c_str(), nullptr, nullptr, args, environ);
    if (error != 0) {
        std::fprintf(stderr, "Couldn't start the game again (error %d)\n", error);
    }
#endif
}
