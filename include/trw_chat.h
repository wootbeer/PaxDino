#ifndef __TRW_CHAT_H__
#define __TRW_CHAT_H__

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

union SDL_Event;

// Netplay chat (src/main/chat.cpp): a few lines at the left of the screen,
// and a line to type in, opened by the Chat binding (Enter or T on the
// keyboard by default; T only in the game's menus) during a match or in the
// menus. Enter sends;
// Escape clears what's typed, then closes it. Messages go through the host (src/main/netplay.cpp).
namespace trw::chat {
    constexpr size_t kMaxLength = 255;

    // Each SDL event, before the game's own key handling
    // (src/main/fps_controls.cpp): true if the chat took it.
    bool handle_event(const SDL_Event& event);
    // Each controller sweep (src/main/fps_controls.cpp): where the game is,
    // for where the chat can open. In the menus Enter is the game's
    // (select), so only the other Chat keys (T) open it there.
    enum class Where { Nowhere = 0, Menus = 1, Match = 2 };
    void set_allowed(Where where);
    // The chat line is open: this PC's player gets no input.
    bool typing();
    // N64 buttons to take out of this PC's read: those bound to a Chat key or
    // button that's held, so opening the chat doesn't also press them.
    uint16_t chat_held_buttons();
    // Default bindings, with the others (src/main/fps_controls.cpp).
    void set_defaults();
    // Once: saved profiles still on the first defaults get the new ones.
    // After the controls config is loaded.
    void update_profiles(const std::filesystem::path& config_dir);
#if defined(__ANDROID__)
    // Once on Android: controller profiles with no Chat binding get the
    // default (the left stick's click).
    void update_android_profiles(const std::filesystem::path& config_dir);
#endif

    // A player's message, from netplay (any thread). `port` 0 is player 1.
    void add_line(int port, std::string_view text);
    // Each controller sweep (src/main/netplay.cpp): the box as it is now.
    void tick();

#if defined(__ANDROID__)
    // The Chat button on the touch screen (ChatButtonView.java): 0 no chat
    // here now, 1 it can open, 2 it's open. Any thread.
    int touch_state();
    // The Chat button: opens the line, with the on-screen keyboard.
    void open_by_touch();
#endif

    // The menu's Netplay tab (src/main/online_menu.cpp) shows the chat while
    // it's up: every line kept (the box over the game shows none then), and
    // a line to send from. `version` changes as lines are added.
    std::vector<std::string> history(uint64_t& version);
    uint64_t history_version();
    // Sends a message as Enter in the chat line does: false if it can't go
    // yet (too many lately), so what was typed should stay.
    bool send_message(std::string_view text);
    // The panel's line has the focus: Enter sends from it (take_panel_send,
    // at the panel's update) instead of going to the menu.
    void set_panel_focused(bool focused);
    bool take_panel_send();

    // Printable ASCII only, no line breaks, at most kMaxLength, trimmed.
    std::string sanitize(std::string_view text);
}

#endif
