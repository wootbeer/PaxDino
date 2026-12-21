// Which ROM is running: the US one (1.0) or the PAL one (Europe; docs/PAL.md).
// Set when the game starts, before any game code runs.
#pragma once
#include <cstdint>

namespace trw {
    enum class GameVersion { US, PAL };

    GameVersion game_version();
    void set_game_version(GameVersion v); // the GameEntry's before_init_callback (src/main/main.cpp)
    inline bool is_pal() { return game_version() == GameVersion::PAL; }

    // A data address (kseg0) the C++ knows from the US ROM, in the running
    // game: unchanged on the US ROM, moved by the runs in pal_addresses.inc
    // on PAL. Only for addresses checked against the PAL code (tools/pal/xlate.py).
    uint32_t data_addr(uint32_t us_addr);
    inline int32_t data_addr(int32_t us_addr) { return (int32_t)data_addr((uint32_t)us_addr); }

    // A menu text ID (a text widget's string, +0x34) the C++ knows from the US
    // ROM, in the running game; on PAL one that has no match gives 0xFFFFFFFF.
    uint32_t text_id(uint32_t us_id);

    // A named US data address, translated each time it's used (the version
    // is only known once a game starts), of the same type as before: int32_t
    // for the MEM_* macros' sign extension, uint32_t elsewhere.
    template <typename T>
    struct GameAddr {
        T us;
        constexpr GameAddr(T v) : us(v) {}
        operator T() const { return (T)data_addr((uint32_t)us); }
    };
}

// An inline US data address in C++ (uint32_t): TRW_DATA(0x801407B8).
#define TRW_DATA(us_addr) (trw::data_addr((uint32_t)(us_addr)))
