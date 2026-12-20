#ifndef __TRW_TOUCH_H__
#define __TRW_TOUCH_H__

#if defined(__ANDROID__)

#include <cstdint>

// On-screen touch controls (Android): the overlay is drawn and touched in
// Java (android/.../TouchControlsView.java), which sends its state here
// (src/android/touch_controls.cpp). The controller read of port 1
// (src/main/fps_controls.cpp) adds it to what the game gets.
namespace trw::touch {
    // What the overlay shows. Hidden: the game isn't reading the controller
    // (the launcher, the settings menu open), so touches go to the menus.
    enum class Mode : int { Hidden = 0, Menus = 1, Match = 2 };

    // The game thread, at each read of port 1: what's on screen now.
    void set_mode(Mode mode);
    Mode mode();

    // The N64 buttons held on the overlay, and its stick (-1..1, up +y).
    uint16_t buttons();
    void stick(float& x, float& y);

    // The look drag since the last call, in radians (yaw right +, pitch up +).
    void take_look(float& yaw, float& pitch);

    // The Touch tab's Chat Button: whether netplay's CHAT button shows.
    bool chat_button();
}

#endif

#endif
