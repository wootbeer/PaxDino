// The running ROM's version and US -> PAL data addresses (include/trw_game_version.h).
#include <algorithm>
#include <atomic>
#include <iterator>

#include "trw_game_version.h"

namespace {
    std::atomic<trw::GameVersion> version{ trw::GameVersion::US };

    struct Run {
        uint32_t first, last;
        int32_t shift;
    };
    // tools/pal/make_pal_config.py: where each stretch of the US data sits in PAL.
    constexpr Run pal_runs[] = {
#include "pal_addresses.inc"
    };
    // And each US menu text ID's PAL one (-1: none).
    constexpr int16_t pal_text_ids[] = {
#include "pal_text_ids.inc"
    };
}

namespace trw {
    GameVersion game_version() { return version.load(std::memory_order_relaxed); }

    void set_game_version(GameVersion v) { version.store(v); }

    uint32_t data_addr(uint32_t us_addr) {
        if (game_version() == GameVersion::US) {
            return us_addr;
        }
        // The last run starting at or below it (the space after a run's last
        // address seen moves with it, up to the next run).
        const Run* run = nullptr;
        for (const Run& r : pal_runs) {
            if (r.first <= us_addr) {
                run = &r;
            }
        }
        return run ? us_addr + (uint32_t)run->shift : us_addr;
    }

    uint32_t text_id(uint32_t us_id) {
        if (game_version() == GameVersion::US) {
            return us_id;
        }
        if (us_id >= std::size(pal_text_ids) || pal_text_ids[us_id] < 0) {
            return 0xFFFFFFFFu;
        }
        return (uint32_t)pal_text_ids[us_id];
    }
}
