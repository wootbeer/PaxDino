# PaxDino: Rage Wars Modernized

You will need the game file from a licensed copy in order to play it.

A native PC and Android port of Turok: Rage Wars, made by statically
recompiling the N64 game with [N64Recomp](https://github.com/N64Recomp/N64Recomp) and running it
on [N64ModernRuntime](https://github.com/N64Recomp/N64ModernRuntime) with
[RT64](https://github.com/rt64/rt64) for rendering. 

Unofficial, and not affiliated with the rights holders. **No game data is
included.** You need your own dump of the game to build or play this.

By [wootbeer](https://github.com/wootbeer).

## Features
- Runs natively on Windows. Linux, Steam Deck and Android builds are experimental.
- Android: touch controls or a controller, custom GPU drivers (Turnip) on
  Snapdragon, and settings sized for phones and 4:3 handhelds.
- Widescreen. 
- High resolutions and framerates.
- Bloom, anti-aliasing, and more.
- Mouse and keyboard with mouse aim, plus modern controller layout.
- Mouse and keyboard controls in game menus.
- Local multiplayer, up to 4 players, each with their own controller or the
  keyboard.
- Online netplay, 2 to 4 players, each on their own PC or phone with their own view:
  join codes, public games and chat. Everyone needs the same PaxDino build
  and the same ROM (USA or PAL); the public games list says which.
- Crossplay: PC and Android play together in the same netplay match.
- USA and PAL ROMs. The PAL one has English, French and Italian
  (Options in the game).
- Mods, on both ROMs. A mod is made for one ROM, and the Mods tab lists the
  ones for yours.
- Texture packs: RT64 packs and Rice packs made for emulators.
- Earn medals in bot matches.
- Character Hands: your first-person hands match the character you picked.
- Co-op Frag Tag trial bug fixed (needs the 1.0 USA ROM).
- Classic and Modern settings presets.
- CRT, Scanlines and LCD screen filters.
- Custom music. Put your own songs in the Music folder.
- Adjustable reverb.
- Unlocks and cheats in the settings, no codes needed.
- Add to Steam from the launcher, with artwork.
- Restart button in the menu, for settings that apply at the next start (PC;
  on Android close the app and open it again).
- Invert Look Up/Down per player.
- Command line options (see below, PC).
- Custom crosshairs.
- And much, much more.

## Game Files
You need your own data file, one of these:

- Turok - Rage Wars (USA)\
  SHA-1 9F8CB190831945F6F707AA8C2B20E04FA4276795 (.z64),
  11C2DD51FFCECC5D8134CEC96FFCF9C44B15DB48 (.v64)
- Turok - Rage Wars (Europe) (En,Fr,It)\
  SHA-1 0B54615930A55675955EEF8D8A22F1DFC34D2B44 (.z64),
  A0173D69A2DFD793B8A23092D7EDC79FA5A61C0C (.v64)

`.n64` files work too. The German ROM isn't supported yet.

Start the game, pick **Load ROM** and select your file. It only has to be
done once. **Change ROM** switches to the other one; the one you loaded
last is the one that starts.

New installs are portable: settings, saves and the ROM are kept in the
game's own folder (a `portable.txt` there marks it; for the Linux AppImage,
the folder the AppImage is in). If you already used an earlier version, your
settings stay where they were. Delete `portable.txt` to use your user folder
instead, or add one to switch to the game's folder.

## Command Line
- `--boot` starts the game without the launcher.
- `--rom FILE` uses FILE as the game's ROM (kept, like Load ROM). Dropping
  the ROM onto PaxDino does the same.
- `--netplay` opens the Netplay screen; `--host` hosts; `--join CODE` joins
  with a join code or address. Not together with `--boot`.
- Any setting can be given for that run only, as `--NAME VALUE` or
  `--NAME=VALUE` (`--NAME` alone means on), e.g.
  `PaxDino --boot --resolution auto --msaa 4x --unlimited-ammo`. It isn't
  saved, unless you change that setting in the menu.
- `--help` lists them all.

## Netplay
Everyone needs the same PaxDino version and their own game file. PCs and
phones play together: a match can mix Windows, Linux, Steam Deck and Android.

**Host**
1. Pick **Netplay** on the launcher and set **Your name**.
2. Optional: turn on **Public** to list your game so anyone can join it.
   **Unlock Everything** gives everyone all the levels, characters, weapons
   and skins. It's on by default.
3. Press **Host** and send the others the join code it shows.
4. Press **Start** once everyone's in.

**Join**
1. Pick **Netplay** on the launcher and set **Your name**.
2. Type the join code and press **Join**, or pick a game from **Public games**.

**Playing**
- The host runs the menus. Everyone picks their own character and loadout.
- Chat: **T** in the menus, **T** or **Enter** in a match. On Android, tap
  **CHAT** in the top right corner (or click the left stick on a
  controller) and type with the phone's keyboard.
- **F2** (on Android, **MENU** then the **Netplay** tab) shows the players
  and their ping, the whole chat with a line to send from, and **Leave
  Game**.
- If the host leaves, you can keep playing and use the menus yourself.

**If you can't connect**
- The host can forward UDP port 47000 to their PC. The others then join
  with the host's public IP instead of the code.
- If the game keeps waiting for someone, the host can raise **Input delay**.

Not used online: Controller Paks (saves), custom music, custom crosshairs,
texture packs and mods.

## Texture Packs
- **RT64 packs** (`.rtz`): **Install Mods** in the Mods tab.
- **Rice packs** (emulator `hires_texture` packs, `.png` files): put the pack's
  folder in `texture_packs`. **Open Folder** under Texture Packs, at the bottom
  of the Graphics tab, opens it, and **Reload** loads a pack you just added. On
  Android, use **Install Pack** there with the pack's `.zip`.

Most packs should work on both ROMs. If both kinds change the same texture, the
RT64 one is used. To make mods, see [docs/MODS.md](docs/MODS.md).

## Download
Get the latest build from the [Releases](https://github.com/wootbeer/PaxDino/releases) page.
- **Windows:** unzip it anywhere and run `PaxDino.exe`.
- **Linux / Steam Deck (experimental):** extract it and run
  `PaxDino-x86_64.AppImage` (make it executable first if needed). Settings and
  saves go in `~/.config/trwrecomp`, the Music folder next to the AppImage.

On Steam Deck, in Desktop Mode, use **Add to Steam** on the launcher (or "Add a
Non-Steam Game" in Steam), then play it from Gaming Mode.

- **Android (experimental):** install `PaxDino-<version>-android.apk` (64-bit,
  Android 9 or newer). Tap **Load ROM** in the launcher and pick your dump.
  Touch controls show when no controller is connected (the **Touch** tab sets
  them up). Netplay works with PCs and other phones: tap **CHAT** in the top
  right corner to chat (a controller's left stick click does too; the Touch
  tab can hide the button); **MENU** then the **Netplay** tab shows the
  players, the whole chat and Leave Game (which closes the app: open it
  again to play online). No custom music on Android yet. On Snapdragon you
  can install a custom GPU driver such as Turnip: **Graphics** tab, **GPU
  Driver**, **Install Driver** (**Remove Driver** takes it away). To send a
  log, long-press the app icon and pick **Share log**. For updates, add
  `https://github.com/wootbeer/PaxDino` in Obtainium: each new APK installs
  over the last.

## Controls
Mouse and keyboard defaults. Change them on the Controls tab. F1 opens the
settings, F2 opens the Cheats tab.

| | In a match | In menus |
|---|---|---|
| W A S D | move | C buttons |
| Mouse | aim | point and click |
| Left click | fire | select |
| Right click / R | weapon's second function | back |
| Mouse wheel / E / Q | next / previous weapon | |
| 1 - 8 | pick a weapon | |
| Space | jump | |
| Enter | | select |
| Esc | pause | back |

Controllers: left stick moves, right stick aims, right trigger fires, left
trigger jumps. Invert Look Up/Down is on the Controls tab.

Android: touch controls show when no controller is connected. In a match the
left side moves, a drag on the right side aims, and the buttons fire, jump
and switch weapons; in the menus, tap what you want. **MENU** opens the
settings, and the **Touch** tab sets look speed, button size and opacity.
The phone's Back button pauses or goes back.

## Building
See [BUILDING.md](BUILDING.md).

## Issues and Limitations

Known:
- Beta.
- Linux, Steam Deck and Android builds are experimental.
- Netplay: Controller Paks (saves and profiles) aren't used online yet.

Else:
- Please see the "Issues" section in GitHub. Screenshots or a short video
  help a lot.
- If the game crashes, attach `crash_log.txt` from the game's folder. If it
  freezes on Windows, wait 15 seconds before closing it and attach
  `hang_log.txt`. `trw_log.txt` helps either way.
- On Android, long-press the app icon, pick **Share log** and attach that.

## Changes
See [CHANGELOG.md](CHANGELOG.md).

## Credits
- [N64Recomp and N64ModernRuntime](https://github.com/N64Recomp) by Mr-Wiseguy
  and contributors, which this port is built with
- [RT64](https://github.com/rt64/rt64) by Dario and contributors, the renderer
- [RecompFrontend](https://github.com/N64Recomp/RecompFrontend) by the N64Recomp
  contributors, the launcher and input layer
- The CRT filter is based on Timothy Lottes' CRT shader, and the LCD filter on
  LCD3x by Gigaherz (both public domain)
- The Rice texture pack support follows RT64's texture_hasher, based on
  GlideN64 and Rice Video (GPL)
- [dr_mp3, dr_flac and dr_wav](https://github.com/mackron/dr_libs) by David
  Reid and [stb_vorbis](https://github.com/nothings/stb) by Sean Barrett (both
  public domain), the custom music decoders
- [libadrenotools](https://github.com/bylaws/libadrenotools) by bylaws, which
  loads custom GPU drivers on Android
- [SDL](https://www.libsdl.org), [RmlUi](https://github.com/mikke89/RmlUi)
  and [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB)
- PromptFont by Yukari "Shinmera" Hafner, available at
  https://shinmera.com/promptfont
- [splat](https://github.com/ethteck/splat), spimdisasm,
  [rabbitizer](https://github.com/Decompollaborate/rabbitizer) and
  [n64sym](https://github.com/shygoo/n64sym), used for the function analysis
  in `tools/`

## License
The project's own code is GPL-3.0; see [COPYING](COPYING). The game itself
remains the property of its rights holders.
