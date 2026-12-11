#ifndef __TRW_RESTART_H__
#define __TRW_RESTART_H__

// The menu's Restart button (src/main/restart.cpp).
namespace trw::restart {
    // Gives the frontend a restart callback. Call before recomp::start.
    void install();
    // If Restart was chosen, starts the game again. Call right before the
    // process ends; it does nothing after the first call.
    void relaunch_if_requested();
    // Starts the game again in a new process, with `argument` (or none) as
    // its only command-line argument. Leave Game uses it with --netplay.
    void start_again(const char* argument);
}

#endif
