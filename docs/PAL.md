# The PAL ROM (Europe, English/French/Italian)

Basic support: it boots, plays and plays netplay with other PAL players.

ROM: `Turok - Rage Wars (Europe) (En,Fr,It)`, game code `NRWX`, 8 MB,
z64 SHA-1 `0b54615930a55675955eef8d8a22f1dfc34d2b44`.

## How it differs from the US ROM

The same program, built again: code and data moved by small amounts, and a
few functions changed. `tools/pal/match_functions.py` pairs the US functions
with the PAL code by instruction pattern (absolute addresses ignored), and
`tools/pal/match_data.py` derives the data addresses from the pairs.

- Main code: ROM `0x1000` to `0x00200400`, as in the US ROM. It shifts by
  small steps (+0x20 to +0x3B0) where code was added; about 2,850 of the
  3,880 US functions match exactly, about 200 changed or are missing.
- Second code block: ROM `0xF0000` (US `0x164000`), `0x52D20` bytes (US
  `0x51A50`), still at `0x00400000`. The PAL ROM also has a stale copy
  further on (around ROM `0x16C000`) that the game doesn't load.
- Data: rodata about +0x3B0, the text +0x16A0 (the English copy; French and
  Italian copies follow it), later data +0xCB90 / +0x119E0, and the
  variables (bss, `0x800E2000` on) +0xC000.

So the PAL ROM needs its own recompiled code (every address in it differs),
but that can be generated from the US setup through these maps: the same
function names, the hooks moved, and PaxDino's own US addresses translated.

## How PaxDino runs it

`tools/pal/make_pal_config.py turokrw.us.z64 turokrw.pal.z64` writes `turokrw.pal.toml`,
`TurokRWSyms/turokrw.pal.syms.toml`, `syms/pal_functions.txt` and
`src/game/pal_addresses.inc`. Run it again after changing `turokrw.us.toml`,
then `N64Recomp turokrw.pal.toml` (with the PAL ROM as `turokrw.pal.z64`),
which writes `RecompiledFuncsPal/`. CMake builds it when it's there.

It reads the match results in `tools/pal/data` (addresses and names only):
`pal_resolved.txt` (resolve.py), `pal_functions_named.txt` (find_functions.py
`--pal`, named after the US functions they match) and `addr_map.json`
(match_data.py). They only need making again if the US function list changes.

- Function names end in `_pal`; the patches follow the code they patch. A
  few are set by hand in the script: the menu text IDs are 4 higher, and PAL
  has one weapon switch function where the US has three alike.
- The PAL game hangs at boot unless the TV type says PAL. That check is
  skipped and the TV type stays NTSC, so the game takes its 60 Hz paths (the
  same speed as the US ROM, and the runtime's 60 Hz display).
- The C++ reads the game's variables through `trw::data_addr` /
  `TRW_DATA` / `trw::GameAddr` (`include/trw_game_version.h`), which move a
  US address to the PAL one. `tools/pal/xlate.py` checks an address against
  the PAL code. Text tables hold three pointers per entry (English, French,
  Italian): the character names are at `0x800DD34C`.
- Menu text IDs (a text widget's string) are places in the game's string
  list, and PAL's has more strings (Language, more Controller Pak messages),
  so the C++ gives US IDs to `trw::text_id`, which looks them up in
  `src/game/pal_text_ids.inc` (made by the same script, matching the strings).
- The public games list asks for both ROMs' games and marks each USA or PAL.
- Checked alike in both ROMs (so nothing to translate): the structures the
  C++ reads (every load/store offset in the matched functions; the player,
  profile and menu-settings sizes), the menu callback tables (so the
  front-end screen numbers), the crosshair's sprite number (751), the song
  numbers, the sound banks (byte for byte, so the sound effect numbers),
  the cheat and unlock bits. The menus' other IDs (widgets, mostly +4 on
  PAL) aren't used by the C++.
- PAL is 1.1: the co-op Frag Tag fix is already in it, so that hook is left
  out.
- The audio microcode is the same as the US one.
- Load ROM and Change ROM take either ROM; the one loaded last starts
  (`rom_choice.txt` in the data folder). PAL has its own mod ID, `trw.pal`,
  as a mod is made for one ROM's code (docs/MODS.md). Netplay's version includes the ROM, so PAL and US
  players don't join each other.

- The language (Options, the byte at `0x8014C789`) works as on the console:
  the menus reload in it when you go back. Its reload function
  (`0x004121E4`) runs on into the next listed one, so the script merges
  them (a cut-short version did nothing; STATUS.md round 213).

Not done: the German ROM (`NRWD`), its own build again.
