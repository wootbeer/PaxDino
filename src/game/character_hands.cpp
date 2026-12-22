// Character Hands (Enhancements tab): the first-person hand in each
// player's character's colours (issue 12). The game draws Turok's hand with
// every weapon, whoever is playing. In each weapon's model the hand is a few
// small colour-indexed textures (back of the hand, knuckles, palm, thumb),
// each loaded with its palette; src/game/widescreen.cpp finds those loads in
// the weapon's part of the frame's display list and points them at palettes
// made here. The textures themselves (the hand's shape and shading) stay the
// game's.
//
// The hand's textures are told apart from the gun's by a hash of their
// colour indices (kHandTextures: six across all the weapons, the same in
// each). Each character's colours are a ramp from dark to light, picked by
// eye from the character's look in the game: a palette colour's brightness
// picks a point on the ramp, so the hand keeps its shading. Raptor and the
// Mantid Mites have their own claws and are left alone, and so is Turok.
#include <cmath>
#include <cstdint>

#include "trw_character_hands.h"
#include "trw_config.h"
#include "recomp.h"

namespace {
    struct Rgb {
        float r, g, b;
    };

    // Dark, middle and light, by the character's number in the game's table
    // (player +0x5E0; the names at 0x800D1FB4).
    struct Ramp {
        bool used;
        Rgb dark, mid, light;
    };

    constexpr Rgb rgb(int r, int g, int b) {
        return Rgb{ r / 255.0f, g / 255.0f, b / 255.0f };
    }

    const Ramp kRamps[] = {
        /*  0 Turok            */ { false, {}, {}, {} },
        /*  1 Mantid Drone     */ { true, rgb(15, 50, 10), rgb(60, 155, 40), rgb(170, 235, 120) },
        /*  2 Campaigner       */ { true, rgb(22, 14, 10), rgb(82, 56, 40), rgb(158, 124, 98) },
        /*  3 Fireborn         */ { true, rgb(22, 6, 2), rgb(140, 42, 8), rgb(255, 160, 45) },
        /*  4 Mantid Soldier   */ { true, rgb(30, 14, 30), rgb(110, 68, 100), rgb(192, 150, 182) },
        /*  5 Adon             */ { true, rgb(80, 85, 110), rgb(190, 198, 222), rgb(248, 250, 255) },
        /*  6 Lord of the Dead */ { true, rgb(50, 8, 5), rgb(150, 40, 25), rgb(222, 150, 120) },
        /*  7 Elite Guard      */ { true, rgb(32, 26, 62), rgb(112, 98, 165), rgb(200, 190, 238) },
        /*  8 Guardian         */ { true, rgb(42, 48, 10), rgb(140, 150, 58), rgb(222, 228, 142) },
        /*  9 Juggernaut       */ { true, rgb(28, 28, 30), rgb(118, 118, 124), rgb(215, 215, 222) },
        /* 10 Oblivion Spawn   */ { true, rgb(26, 8, 16), rgb(98, 40, 62), rgb(178, 100, 122) },
        /* 11 Bastille         */ { true, rgb(12, 15, 30), rgb(60, 72, 110), rgb(150, 168, 215) },
        /* 12 Syra             */ { true, rgb(8, 8, 10), rgb(44, 42, 48), rgb(130, 125, 136) },
        /* 13 Symbiont         */ { true, rgb(34, 40, 62), rgb(120, 130, 165), rgb(202, 208, 235) },
        /* 14 Tal Set          */ { true, rgb(80, 62, 56), rgb(200, 186, 170), rgb(250, 245, 236) },
        /* 15 Raptor           */ { false, {}, {}, {} },
        /* 16 Mantid Mites     */ { false, {}, {}, {} },
    };
    constexpr int kCharacters = sizeof(kRamps) / sizeof(kRamps[0]);

    // FNV-1a over the bytes of the hand's textures (colour indices, as in
    // RDRAM) in each weapon model.
    const uint32_t kHandTextures[] = {
        0x40EDCAC1, // back of the hand
        0x5E05EFD4, // back of the hand (shotgun, assault rifle)
        0x1BAA5E8F, // knuckles
        0x74953191, // palm
        0x803413F6, // thumb (256 colours)
        0x5B9501DE, // thumb (shotgun, assault rifle)
    };

    Rgb unpack(uint16_t c) {
        return Rgb{ ((c >> 11) & 31) / 31.0f, ((c >> 6) & 31) / 31.0f, ((c >> 1) & 31) / 31.0f };
    }

    uint16_t pack(const Rgb& c, uint16_t alpha) {
        auto chan = [](float v) {
            int i = (int)std::lround(v * 31.0f);
            return (uint16_t)(i < 0 ? 0 : i > 31 ? 31 : i);
        };
        return (uint16_t)((chan(c.r) << 11) | (chan(c.g) << 6) | (chan(c.b) << 1) | (alpha & 1));
    }

    Rgb lerp(const Rgb& a, const Rgb& b, float t) {
        return Rgb{ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
    }

    // Turok's skin in the middle of its brightness and near its brightest.
    constexpr float kSkinMid = 0.42f;
    constexpr float kSkinLight = 0.85f;
}

bool trw::hands::enabled() {
    return trw::config::get_option(trw::config::Option::CharacterHands);
}

bool trw::hands::recolours(int character) {
    return character >= 0 && character < kCharacters && kRamps[character].used;
}

bool trw::hands::is_hand_texture(uint8_t* rdram, uint32_t texture, uint32_t bytes) {
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < bytes; i++) {
        h = (h ^ (uint8_t)MEM_B(i, (gpr)(int32_t)texture)) * 16777619u;
    }
    bool known = false;
    for (uint32_t k : kHandTextures) {
        known = known || k == h;
    }
    return known;
}

void trw::hands::recolour(int character, const uint16_t* in, uint16_t* out, int count) {
    const Ramp& ramp = kRamps[character];
    for (int i = 0; i < count; i++) {
        Rgb c = unpack(in[i]);
        float lum = 0.299f * c.r + 0.587f * c.g + 0.114f * c.b;
        Rgb to = lum <= kSkinMid ? lerp(ramp.dark, ramp.mid, lum / kSkinMid)
                                 : lerp(ramp.mid, ramp.light, std::fmin(1.0f, (lum - kSkinMid) / (kSkinLight - kSkinMid)));
        out[i] = pack(to, in[i]);
    }
}
