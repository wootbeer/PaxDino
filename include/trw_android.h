#ifndef __TRW_ANDROID_H__
#define __TRW_ANDROID_H__

#if defined(__ANDROID__)
namespace recomp::config { class Config; }

namespace trw::android {
    // Called first thing in main(): sends stdout/stderr to logcat (tag "PaxDino") and log.txt,
    // lets the renderer find the game's surface again after the app was in the background, and
    // makes the app's private storage folder the working directory, which is where the activity
    // has copied assets/ and where relative paths such as crash_log.txt land
    // (src/android/android_startup.cpp).
    void startup();
    // Once per game frame in a match: performance hints for Android and the frame rate in the
    // log (src/android/perf.cpp).
    void perf_frame();
    // The Graphics tab's GPU Driver option and its Install Driver button: the phone's own Vulkan
    // driver or a custom one such as Turnip (src/android/android_gpu.cpp).
    void add_gpu_driver_option(recomp::config::Config& graphics);
    // Once the config is loaded and before the renderer starts: opens the chosen driver for plume.
    // A driver that didn't get the game started last time is dropped for the phone's own.
    void load_gpu_driver();
    // From the game's controller read, outside netplay: while the app is in the background
    // (another app in front, the screen off) the game waits here, so it doesn't use the CPU
    // there (Android closes apps that do) (src/android/android_startup.cpp).
    void wait_while_in_background();
    // On a quit or the app going to the background: a custom GPU driver in use counts as having
    // started (src/android/android_gpu.cpp).
    void gpu_driver_ran();
}
#endif

#endif
