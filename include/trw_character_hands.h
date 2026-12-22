#pragma once

#include <cstdint>

// Character Hands: the first-person hand in the player's character's colours
// (src/game/character_hands.cpp).
namespace trw::hands {
    // The Enhancements tab's option.
    bool enabled();
    // Whether `character` (player +0x5E0) gets hands of its own colours.
    bool recolours(int character);
    // Whether a colour-indexed texture (`bytes` at `texture`, in RDRAM) is
    // one of the first-person hand's.
    bool is_hand_texture(uint8_t* rdram, uint32_t texture, uint32_t bytes);
    // The palette in `character`'s colours.
    void recolour(int character, const uint16_t* in, uint16_t* out, int count);
}
