#pragma once

#include "librecomp/config.hpp"

// Texture packs (src/main/texture_packs.cpp), two kinds:
// - RT64 packs (.rtz, or a mod with an rt64.json): mods, in the Mods tab.
// - Rice packs (an emulator's hires_texture pack, .png files named by their
//   texture): the texture_packs folder, with an option on the Graphics tab.
// Where both change a texture, the RT64 one is used. Both are off in netplay,
// as mods are.
namespace trw::texture_packs {
    // Teaches the mod loader RT64 packs. Before recomp::mods::scan_mods()
    // (recomp::start calls it).
    void register_rt64_packs();
    // The Graphics tab's option and its buttons.
    void add_option(recomp::config::Config& graphics);
    // Loads the Rice packs, or lets go of them, by the option. Once the
    // settings are loaded, then whenever the option changes.
    void apply();
    // Rice packs off until the program ends, the option left as it is.
    void disable_for_session();
}
