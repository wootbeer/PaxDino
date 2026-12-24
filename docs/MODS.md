# Making mods

PaxDino loads N64Recomp mods (`.nrm`), from the Mods tab. The
[snprecomp mod template](https://github.com/wootbeer/snprecomp-mod-template)
is a good start: its README covers the tools, hooks, patches and options.
Change these in `mod.toml`:

| | USA ROM | PAL ROM |
|---|---|---|
| `game_id` | `trw` | `trw.pal` |
| `func_reference_syms_file` | `TurokRWSyms/turokrw.us.syms.toml` | `TurokRWSyms/turokrw.pal.syms.toml` |

`minimum_recomp_version` is PaxDino's version, `0.1.14` or later for PAL.

## USA and PAL

A mod is made for one ROM: the code and the data are at different addresses.
To support both, build it twice, with a different `id` for each.

- **Functions:** a PAL function has the US one's name with `_pal` after it
  (`func_0021CBAC` is `func_0021CBAC_pal`), so the number in it is the US
  address. The Nintendo library's (`osContGetReadData`) keep their names. About
  200 functions changed or are missing on PAL.
- **Variables:** an address found on one ROM has to be found again on the
  other. docs/PAL.md has the usual distances, and
  `tools/pal/data/addr_map.json` the known pairs.
- **ROM patches** (`patch.bps`): one made from each ROM.

## Functions to leave alone

A mod that hooks or patches a function gets the ROM's own version of it, so
PaxDino's changes to that function are lost. The ones PaxDino changes are the
`func = ` lines in `turokrw.us.toml` (`turokrw.pal.toml` for PAL).

`recomp_printf` isn't there yet: a mod that uses it won't load.

## Texture packs

- **RT64 packs:** a `.rtz` is a zip with an `rt64.json`. Without a `mod.json`
  it's listed on both ROMs. With one, only on its `game_id`'s.
- **Rice packs:** `.png` or `.dds` files named `NAME#CRC#FORMAT#SIZE_all.png`
  (or `#PALETTECRC_ciByRGBA.png`). `_rgb.png` with `_a.png` works too.

Mods and texture packs are off in netplay.
