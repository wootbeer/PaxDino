// The launcher's Preset entry, under Settings: "Preset: Modern" or
// "Preset: Classic", switching on a click. A preset sets only the options
// listed below (each in its own tab's settings file, saved as the menu's
// Apply would); every other setting stays as the player left it. Which one
// was picked last is kept in general.json ("preset", hidden). Modern is the
// default: the options of our own default to its values, and on the first
// launch (no graphics.json yet) the whole list is applied, since the
// frontend's graphics defaults are its own.
#include "trw_presets.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>

#include "librecomp/config.hpp"
#include "librecomp/game.hpp"
#include "recompui/config.h"
#include "recompui/recompui.h"
#include "base/ui_launcher.h"
#include "trw_config.h"

namespace {
    bool first_launch = false;
    recompui::GameOption* preset_option = nullptr;

    enum class Preset : uint32_t {
        Classic = 0,
        Modern = 1,
    };

    // Downsampling Quality's values (the frontend's DownsamplingOption).
    constexpr uint32_t kDownsampleOff = 0;
    constexpr uint32_t kDownsample4x = 4;

    Preset current_preset() {
        return static_cast<Preset>(std::get<uint32_t>(recompui::config::get_general_config().get_option_value("preset")));
    }

    std::string title_for(Preset preset) {
        return preset == Preset::Modern ? "Preset: Modern" : "Preset: Classic";
    }

    // 4x anti-aliasing, or the most the graphics card allows.
    uint32_t modern_msaa(recomp::config::Config& graphics) {
        using AA = ultramodern::renderer::Antialiasing;
        size_t index = graphics.get_config_schema().options_by_id.at(recompui::config::graphics::options::msaa_option);
        for (AA aa : { AA::MSAA4X, AA::MSAA2X }) {
            if (!graphics.get_enum_option_disabled(index, static_cast<uint32_t>(aa)) && !graphics.is_config_option_disabled(index)) {
                return static_cast<uint32_t>(aa);
            }
        }
        return static_cast<uint32_t>(AA::None);
    }

    void apply(Preset preset) {
        namespace gfx = recompui::config::graphics::options;
        using namespace ultramodern::renderer;
        const bool modern = preset == Preset::Modern;
        auto e = [](auto value) { return recomp::config::ConfigValueVariant{ static_cast<uint32_t>(value) }; };

        recomp::config::Config& graphics = recompui::config::get_graphics_config();
        graphics.update_option_value(gfx::res_option, e(modern ? Resolution::Original2x : Resolution::Original));
#if defined(__ANDROID__)
        // Phones and handhelds: Modern without the PC's extra cost (4x downsampling on 2x is the
        // picture drawn at 8x, MSAA, and every frame of a 120 Hz screen): 2x at the game's rate.
        graphics.update_option_value(gfx::ds_option, e(kDownsampleOff));
        graphics.update_option_value(gfx::ar_option, e(modern ? AspectRatio::Expand : AspectRatio::Original));
        graphics.update_option_value(gfx::rr_option, e(RefreshRate::Original));
        graphics.update_option_value(gfx::msaa_option, e(Antialiasing::None));
#else
        graphics.update_option_value(gfx::ds_option, e(modern ? kDownsample4x : kDownsampleOff));
        graphics.update_option_value(gfx::ar_option, e(modern ? AspectRatio::Expand : AspectRatio::Original));
        graphics.update_option_value(gfx::rr_option, e(modern ? RefreshRate::Display : RefreshRate::Original));
        graphics.update_option_value(gfx::msaa_option, e(modern ? modern_msaa(graphics) : static_cast<uint32_t>(Antialiasing::None)));
#endif
        graphics.update_option_value("bloom", e(modern ? trw::config::Bloom::Low : trw::config::Bloom::Off));
        graphics.update_option_value(gfx::hr_option, e(modern ? HUDRatioMode::Full : HUDRatioMode::Original));
        graphics.update_option_value("screen_filter", e(modern ? trw::config::ScreenFilter::Scanlines : trw::config::ScreenFilter::None));
        graphics.update_option_value("screen_filter_menus_only", modern);
        // After the filter: choosing one turns the panels on (extras_config.cpp).
        graphics.update_option_value("no_menu_scanlines", modern);
        graphics.save_config();

        recomp::config::Config& general = recompui::config::get_general_config();
        general.update_option_value("menu_cursor", modern);
#if defined(__ANDROID__)
        // Android is played mostly with a controller or touch: off with either preset.
        const bool look_spring = false;
#else
        const bool look_spring = modern;
#endif
        general.update_option_value("look_spring_override", look_spring);
        for (int player = 2; player <= 4; player++) {
            general.update_option_value("look_spring_override_p" + std::to_string(player), look_spring);
        }
        general.update_option_value("preset", e(preset));
        general.save_config();

        recomp::config::Config& sound = recompui::config::get_sound_config();
        sound.update_option_value("weapon_reverb", modern);
        if (modern) {
            sound.update_option_value("weapon_reverb_amount", 50.0);
        }
        sound.save_config();

        recomp::config::Config& enhancements = recompui::config::get_config("enhancements");
        enhancements.update_option_value("idle_demo", !modern);
        enhancements.update_option_value("character_hands", modern); // Classic: always Turok's hands
        enhancements.save_config();
    }
}

#if defined(__ANDROID__)
namespace {
    // Android test builds before this one applied the PC's Modern graphics on the first launch
    // (too heavy for phones): applied again once, the Android way.
    const char* kAndroidPresetMarker = "android_preset_v1";
    // Test builds before this one turned Look Spring Override on: turned off once.
    const char* kAndroidLookSpringMarker = "android_look_spring_v1";

    void write_marker(const char* name, const char* text) {
        FILE* f = std::fopen((recomp::get_config_path() / name).string().c_str(), "w");
        if (f != nullptr) {
            std::fputs(text, f);
            std::fclose(f);
        }
    }
}
#endif

void trw::presets::note_first_launch() {
    std::error_code ec;
    first_launch = !std::filesystem::exists(recomp::get_config_path() / (recompui::config::graphics::id + ".json"), ec);
#if defined(__ANDROID__)
    if (!std::filesystem::exists(recomp::get_config_path() / kAndroidPresetMarker, ec)) {
        first_launch = true;
    }
#endif
}

void trw::presets::apply_first_launch() {
    if (first_launch) {
        apply(Preset::Modern);
#if defined(__ANDROID__)
        write_marker(kAndroidPresetMarker, "The Modern preset was applied with the Android graphics settings.\n");
#endif
    }
#if defined(__ANDROID__)
    std::error_code ec;
    if (!std::filesystem::exists(recomp::get_config_path() / kAndroidLookSpringMarker, ec)) {
        recomp::config::Config& general = recompui::config::get_general_config();
        general.update_option_value("look_spring_override", false);
        for (int player = 2; player <= 4; player++) {
            general.update_option_value("look_spring_override_p" + std::to_string(player), false);
        }
        general.save_config();
        write_marker(kAndroidLookSpringMarker, "Look Spring Override was turned off for Android.\n");
    }
#endif
}

void trw::presets::add_launcher_option(recompui::GameOptionsMenu* options) {
    preset_option = options->add_option(title_for(current_preset()), [] {
        Preset next = current_preset() == Preset::Modern ? Preset::Classic : Preset::Modern;
        apply(next);
        preset_option->set_title(title_for(next));
    });
    // Smaller than the entries above it.
    preset_option->get_label()->set_font_size(28.0f);
    preset_option->set_padding_top(4.0f);
    preset_option->set_padding_bottom(12.0f);
}
