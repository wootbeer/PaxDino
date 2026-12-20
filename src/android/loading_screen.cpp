// The loading screen between Start Game and the game's first picture (Android): what the app
// is waiting for, for LoadingView.java. On a phone's first start the renderer's main shaders
// (RT64's ubershader pipelines) take a while to compile, and the game's first frame waits for
// them (lib-patches/rt64/0022 counts them). Later starts take them from the pipeline cache.
#include <jni.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>

#include "ultramodern/ultramodern.hpp"

namespace RT64 {
    extern std::atomic<uint32_t> UberPipelinesReady;
    extern std::atomic<uint32_t> UberPipelinesTotal;
    extern std::atomic<uint64_t> GameFramesPresented;
}

namespace {
    enum Phase { NotStarted = 0, Graphics = 1, Starting = 2, Done = 3 };

    using Clock = std::chrono::steady_clock;
    bool started = false;
    bool done = false;
    bool graphics_noted = false;
    Clock::time_point start_time;
    double graphics_seconds = 0.0;
    uint64_t frames_at_start = 0;

    double since_start() {
        return std::chrono::duration<double>(Clock::now() - start_time).count();
    }
}

// From LoadingView (the UI thread, a few times a second):
// { phase, pipelines ready, pipelines in all, seconds since Start Game }.
extern "C" JNIEXPORT jfloatArray JNICALL Java_io_github_wootbeer_paxdino_LoadingView_nativeLoadingState(JNIEnv* env, jclass) {
    int phase = NotStarted;
    uint32_t ready = RT64::UberPipelinesReady.load();
    uint32_t total = RT64::UberPipelinesTotal.load();
    if (done) {
        phase = Done;
    }
    else if (ultramodern::is_game_started()) {
        if (!started) {
            started = true;
            start_time = Clock::now();
            frames_at_start = RT64::GameFramesPresented.load();
        }
        bool graphics_ready = total == 0 || ready >= total;
        if (graphics_ready && !graphics_noted) {
            graphics_noted = true;
            graphics_seconds = since_start();
        }
        if (RT64::GameFramesPresented.load() > frames_at_start) {
            done = true;
            phase = Done;
            std::printf("[TRW] start: the game's first picture %.1f s after Start Game (graphics ready at %.1f s)\n",
                since_start(), graphics_seconds);
            std::fflush(stdout);
        }
        else {
            phase = graphics_ready ? Starting : Graphics;
        }
    }
    jfloat values[4] = { (jfloat)phase, (jfloat)ready, (jfloat)total, started ? (jfloat)since_start() : 0.0f };
    jfloatArray array = env->NewFloatArray(4);
    if (array != nullptr) {
        env->SetFloatArrayRegion(array, 0, 4, values);
    }
    return array;
}
