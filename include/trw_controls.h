#ifndef __TRW_CONTROLS_H__
#define __TRW_CONTROLS_H__

#include <cstdint>
#include <filesystem>
#include <string>

// Mouse and keyboard controls (src/main/fps_controls.cpp).
namespace trw::controls {
    // Default keyboard bindings. Call before the config tabs are created.
    void set_keyboard_defaults();
    // Default controller bindings (modern dual-stick). Call with the above.
    void set_controller_defaults();
    // Once: saved controller profiles still on the old defaults get the new
    // ones. Call after the controls config is loaded.
    void update_controller_profiles(const std::filesystem::path& config_dir);
    // Starts tracking mouse buttons and the wheel. Call once SDL is up.
    void init();
    // ultramodern input callbacks: polls the inputs, then the player's
    // bindings plus mouse look.
    void poll_input();
    bool get_input(int player_index, uint16_t* buttons, float* x, float* y);
    // The N64 buttons the game last read on a controller port (0-3), the
    // keyboard and mouse included. 0 for other ports.
    uint16_t buttons_held(int port);
    // The mouse cursor in the game's menus (include/trw_menu_cursor.h):
    // true while it shows, with its position as a fraction of the window.
    bool menu_cursor(float& x, float& y);
    // The game's camera call (src/game/extras.cpp): mouse look is applied
    // there, once a frame like a stick. Each display list as it goes to the
    // renderer (src/main/main.cpp), for the frame timing log.
    void camera_begin();
    void display_list_sent(uint32_t dl_address);
    // Netplay: the character a controller port's player has (from the match
    // now, or the last one), as the game names it; "" if not known yet.
    std::string character_name(int port);
#if defined(__ANDROID__)
    // The touch controls' weapon buttons (src/android/touch_controls.cpp):
    // the next (1) or previous (-1) weapon, as the mouse wheel.
    void touch_weapon_step(int step);
#endif
    // Set at boot (tlb_views.cpp) so the controls can read the game's state.
    extern uint8_t* rdram;
}

#endif
