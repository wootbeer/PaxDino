// On-screen touch controls (include/trw_touch.h): the state the Java overlay
// (TouchControlsView) sends, and what it asks about the game.
#include "trw_touch.h"
#include "trw_config.h"
#include "trw_controls.h"

#include <jni.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>

namespace {
    using Clock = std::chrono::steady_clock;

    std::atomic<int> current_mode{ (int)trw::touch::Mode::Hidden };
    std::atomic<int64_t> mode_set_at{ 0 }; // Clock ticks of the last set_mode

    std::atomic<uint32_t> held_buttons{ 0 };
    std::atomic<float> stick_x{ 0.0f }, stick_y{ 0.0f };

    std::mutex look_mutex;
    float look_yaw = 0.0f, look_pitch = 0.0f;

    // The Touch tab's options, as last read on the game thread (the overlay
    // asks from its own).
    std::atomic<int> show_option{ 0 };
    std::atomic<float> size_option{ 1.0f }, opacity_option{ 0.5f }, look_speed_option{ 50.0f };
    std::atomic<bool> chat_button_option{ true };

    // Radians per dp of drag at the default Look Speed: about a quarter turn
    // for a drag across half a phone's height.
    constexpr float kRadiansPerDp = 0.0055f;

    float radians_per_dp() {
        float speed = std::clamp(look_speed_option.load(), 0.0f, 100.0f);
        if (speed <= 0.0f) {
            return 0.0f;
        }
        // Half the default at 0%, three times it at 100%, evenly per step
        // (as Mouse Sensitivity).
        float range = speed < 50.0f ? 2.0f : 3.0f;
        return kRadiansPerDp * std::pow(range, (speed - 50.0f) / 50.0f);
    }

    int64_t now_ticks() {
        return Clock::now().time_since_epoch().count();
    }
}

void trw::touch::set_mode(Mode mode) {
    int64_t now = now_ticks();
    current_mode.store((int)mode);
    mode_set_at.store(now);
    if (mode != Mode::Match) {
        std::scoped_lock lock(look_mutex);
        look_yaw = look_pitch = 0.0f;
    }
    // The options a few times a second, not at every read.
    static int64_t settings_read_at = 0;
    if (settings_read_at != 0 && Clock::duration(now - settings_read_at) < std::chrono::milliseconds(250)) {
        return;
    }
    settings_read_at = now;
    trw::config::TouchSettings settings = trw::config::get_touch_settings();
    show_option.store(settings.show);
    size_option.store(settings.size);
    opacity_option.store(settings.opacity);
    look_speed_option.store(settings.look_speed);
    chat_button_option.store(settings.chat_button);
}

bool trw::touch::chat_button() {
    return chat_button_option.load();
}

trw::touch::Mode trw::touch::mode() {
    // No read for a while (the game paused for the settings menu, or
    // stopped): nothing to show.
    auto since = Clock::duration(now_ticks() - mode_set_at.load());
    if (since > std::chrono::milliseconds(400)) {
        return Mode::Hidden;
    }
    return (Mode)current_mode.load();
}

uint16_t trw::touch::buttons() {
    return (uint16_t)held_buttons.load();
}

void trw::touch::stick(float& x, float& y) {
    x = stick_x.load();
    y = stick_y.load();
}

void trw::touch::take_look(float& yaw, float& pitch) {
    std::scoped_lock lock(look_mutex);
    yaw = look_yaw;
    pitch = look_pitch;
    look_yaw = look_pitch = 0.0f;
}

// JNI, from TouchControlsView (the UI thread).
extern "C" {

JNIEXPORT void JNICALL Java_io_github_wootbeer_paxdino_TouchControlsView_nativeTouchInput(JNIEnv*, jclass, jint buttons, jfloat x, jfloat y) {
    held_buttons.store((uint32_t)buttons & 0xFFFFu);
    stick_x.store(std::clamp((float)x, -1.0f, 1.0f));
    stick_y.store(std::clamp((float)y, -1.0f, 1.0f));
}

// A drag on the look side, in dp (screen x right, y down).
JNIEXPORT void JNICALL Java_io_github_wootbeer_paxdino_TouchControlsView_nativeTouchLook(JNIEnv*, jclass, jfloat dx, jfloat dy) {
    if (trw::touch::mode() != trw::touch::Mode::Match || !std::isfinite(dx) || !std::isfinite(dy)) {
        return;
    }
    float scale = radians_per_dp();
    std::scoped_lock lock(look_mutex);
    look_yaw += dx * scale;
    // Screen y grows downward; pitch grows looking up.
    look_pitch -= dy * scale;
}

JNIEXPORT void JNICALL Java_io_github_wootbeer_paxdino_TouchControlsView_nativeTouchWeapon(JNIEnv*, jclass, jint step) {
    if (trw::touch::mode() == trw::touch::Mode::Match && (step == 1 || step == -1)) {
        trw::controls::touch_weapon_step(step);
    }
}

JNIEXPORT jint JNICALL Java_io_github_wootbeer_paxdino_TouchControlsView_nativeTouchMode(JNIEnv*, jclass) {
    return (jint)trw::touch::mode();
}

// The Touch tab: { show (0 Auto, 1 On, 2 Off), button size (1 = normal), opacity (0-1) }.
JNIEXPORT jfloatArray JNICALL Java_io_github_wootbeer_paxdino_TouchControlsView_nativeTouchSettings(JNIEnv* env, jclass) {
    jfloat values[3] = { (jfloat)show_option.load(), size_option.load(), opacity_option.load() };
    jfloatArray array = env->NewFloatArray(3);
    if (array != nullptr) {
        env->SetFloatArrayRegion(array, 0, 3, values);
    }
    return array;
}

}
