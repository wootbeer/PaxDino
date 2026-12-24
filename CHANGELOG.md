# Changelog

## [0.1.14 Beta] - 2026-12-24

### Added
- Mods on the PAL ROM. A mod is made for one ROM, so the Mods tab only shows
  the ones for the ROM you're on
- Texture packs, on both ROMs:
  - RT64 packs (.rtz): install them from the Mods tab
  - Rice packs (the hires_texture kind made for emulators): put them in the
    texture_packs folder. Texture Packs on the Graphics tab turns them on or
    off and has buttons to open the folder and reload. On Android, Install
    Pack takes the pack's .zip
- Texture packs are off in netplay, like mods
- Texture packs are new and only tried with test packs so far, so let me know
  if one doesn't work

### Fixed
- Joining a netplay game turned your mods off for good, not just for the
  session
- Netplay: public games from players on IPv6 could be missing from the list,
  because they all shared one limit on new games. This is fixed on the join
  code server, so it doesn't need a game update

## [0.1.13 Beta] - 2026-12-22

### Added
- Character Hands (Enhancements tab, on by default): your first-person
  hands take your character's colours instead of always being Turok's,
  with every weapon. Raptor and the Mantid Mites keep their own claws.
  It's only how your screen looks, so it's fine in netplay and each player
  can have it on or off. The Classic preset turns it off

### Fixed
- PAL: the Language option now changes the menus too (French and
  Italian), not just the text in a match
- PAL: the Mods tab crashed the game. It now says mods aren't available
  for that ROM

## [0.1.12 Beta] - 2026-12-21

### Added
- The PAL ROM (Europe, English/French/Italian). Load ROM or Change ROM takes
  either one, and the one you loaded last starts. It runs at 60 like the US
  one. Netplay works between players on the same ROM (PAL with PAL, US with
  US), and the public games list says USA or PAL by each game. Mods are
  off on PAL, and it's English only for now
- The Netplay screen says which ROM you're on (USA or PAL), next to its
  title

### Changed
- Loading a version PaxDino doesn't run (like the German ROM) says which
  ones it does run

## [0.1.11 Beta] - 2026-12-20

### Added
- Android build (experimental, 64-bit, Android 9 and up). Load ROM picks
  your dump, touch controls when no controller is connected (set them up on
  the Touch tab), a loading screen on the first start while the graphics get
  ready, and Share log on the app icon. Lighter graphics defaults and softer
  bloom than on PC. No custom music on Android yet
- Netplay on Android, with PCs and other phones. Touch works in netplay,
  and a CHAT button in the top right corner opens the chat with the
  phone's keyboard (on a controller the left stick click opens it,
  changeable on the Controls tab). Chat Button on the Touch tab hides it.
  The chat sits low on the screen as on PC and moves up above the keyboard
  while you type
- Custom GPU drivers on Android for Snapdragon, like Turnip: Graphics tab,
  GPU Driver, Install Driver (Remove Driver takes one away again). If a
  driver won't start, the next start goes back to the phone's own
- Invert Look Up/Down on the Controls tab, per player: turn it off and
  pushing the stick up looks up. On by default, as in the original game
- Netplay chat in the menu's Netplay tab (F2): the whole chat so far, and a
  line to type and send from

### Changed
- Netplay chat can be opened from the start, at the intro and title
  screens too, not just once the main menu is up. Enter still skips and
  selects there

### Fixed
- The settings' tabs ran into each other on 4:3 and 16:10 screens: the
  menus now shrink to fit the width too
- Holding T to open the chat typed an extra t
- Closing PaxDino after hosting a game left its port forward on the router
  (UPnP), so another PC or phone on the same network couldn't get one for
  hours. It's taken off as PaxDino closes now

Everyone in a netplay match needs 0.1.11.

## [0.1.10 Beta] - 2026-12-11

### Added
- About in the launcher, with credits and a link to my GitHub
- Dropping the ROM onto PaxDino loads it, like `--rom`
- On Windows, if the game stops responding, hang_log.txt says where it's
  stuck

### Changed
- Restart starts the game fresh, without the command line it was started
  with (so a setting changed in the menu sticks, and `--host` doesn't host
  again)
- `--boot` together with `--netplay`, `--host` or `--join` now says so
  instead of ignoring the netplay part

### Fixed
- `--rom` with a ROM next to the AppImage, or with accented letters in the
  path on Windows
- `--rom=FILE` and `--join=CODE` work like `--rom FILE` and `--join CODE`
- `--help` printed twice in a Linux terminal
- Netplay could say the host's settings changed if you changed Look Spring
  Override while waiting in the lobby
- Crash logs for stack overflows in the game itself, not just the launcher
- With DS4Windows running, the game closed on launch unless HidHide was
  hiding the controller
- trw_log.txt could have lines written over each other on Windows
- On Windows the game could now and then freeze right as the launcher
  showed
- Starting PaxDino without its assets folder (from inside the zip, say)
  crashed; now it says what's missing

Everyone in a netplay match needs 0.1.10.

## [0.1.9 Beta] - 2026-11-23

### Added
- Command line: `--boot`, `--rom FILE`, `--host`, `--join CODE`, and any
  setting for that run (`--help` lists them). See the README
- Graphics API in Graphics (Windows): D3D12 or Vulkan, for the next start
- A message when the graphics driver stops responding, instead of a crash
- Crash logs also catch crashes that used to close the game without one
- Restart button in the menu (and in the quit prompt)

### Changed
- New installs are portable: settings, saves and the ROM go in the game's
  folder. Existing setups stay where they are

### Fixed
- The Linux builds of 0.1.7 and 0.1.8 closed as soon as the game started
  (they were packaged without the audio microcode). 0.1.8's Linux download
  is replaced with a fixed one
- Netplay: a host can't change the match settings after you've joined

Everyone in a netplay match needs 0.1.9.

## [0.1.8 Beta] - 2026-11-07

### Added
- Stick Sensitivity in Controls, for controllers

### Changed
- Look Spring Override says it's meant for mouse control

### Fixed
- With Look Spring Override on, looking up and down with a controller was
  slow, drifted, and crawled to a stop after letting go

## [0.1.7 Beta] - 2026-11-04

### Added
- Online netplay for 2 to 4 players. See Netplay in the README
- Join codes, so most people don't need to forward a port
- Public games list
- Chat, nicknames and Leave Game
- Unlock Everything for netplay, on by default
- The Netplay screen tells you when there's a newer version

### Changed
- Controls and Mods are now tabs in Settings
- The Modern preset uses Scanlines instead of CRT

### Fixed
- Sound crackling on slower PCs
- Some controllers weren't recognized
- The picture was cut off on 4K screens with display scaling
- Only one crosshair showed in split screen with a custom crosshair
- The widescreen background didn't reach the bottom on the main menu and
  level select
- The window could open behind other windows on Windows

## [0.1.6 Beta] - 2026-10-26

### Fixed
- Mouse look could write to the last match's player after quitting, a
  possible cause of the crash after restarting matches

## [0.1.5 Beta] - 2026-10-23

### Fixed
- Another crash after quitting and restarting matches: the game's memory
  was written to through the last match's players

## [0.1.4 Beta] - 2026-10-22

### Fixed
- The red transition at the end of a trial played twice as fast with the
  Framerate above Original
- The game could crash on purpose when a frame took more than 20 seconds
  (a leftover hang check from the console)
- A crash after quitting and restarting matches several times

## [0.1.3 Beta] - 2026-10-20

### Changed
- Medals in Solo Matches also gives the match medals in trials, not just the
  trial medals

### Fixed
- Medals in Solo Matches didn't count wins toward the arena medals
- Crash logs now include which thread crashed and its call stack, for
  crashes outside the game code
- Bastille's shield came back twice as fast with the Framerate above
  Original
- Frag Tag's tag switch timer ran twice as fast with the Framerate above
  Original

## [0.1.2 Beta] - 2026-10-17

### Changed
- Matches run at 60 frames a second when the Framerate (Graphics) is above
  Original, so the mouse aims without the lag. Original keeps the game's 30
  frames a second
- Mouse Sensitivity covers a wider, more usable range, and the default is
  faster

### Fixed
- Mouse look stopped for a moment when switching weapons
- The level stuttered when turning fast
- Turning with the mouse wasn't as smooth as with a gamepad
- Character models showed over the level's name at the start of a match

## [0.1.1 Beta] - 2026-10-17

### Added
- Field of View slider in Graphics
- Double click a slider in the settings to put it back to its default
- Rapid Fire: Semi-Auto. Fires as fast as you press, holding fires at the
  normal rate

### Fixed
- The objective text at the start of a trial was missing
- The weapon wheel flashed on screen when picking a weapon with the mouse
  wheel, Q / E or the number keys
- Local Multiplayer forgot which controller or keyboard each player had on
  every launch
- Custom Music went silent in the pause menu. It now plays on through it
- Rapid Fire didn't fire some weapons while held
- Rapid Fire let the Cerebral Bore, PFM Mine, Iron Claw and Sentry Turret
  pickups be used over and over

## [0.1.0 Beta] - 2026-10-16

First public beta. Compared to the original N64 game:

### Added
- Native Windows build, plus experimental Linux and Steam Deck builds
- ROM picker. Accepts .z64, .n64 and .v64
- Widescreen, with the HUD on the screen edges
- High resolutions and framerates, with smooth motion
- Mouse and keyboard, with mouse aim and a mouse cursor in menus
- Weapon picks with the mouse wheel, Q / E and the number keys
- Modern controller layout by default (right stick aims, triggers fire and
  jump), all remappable
- Local multiplayer with up to 4 players, each on their own controller or
  the keyboard
- Classic / Modern presets on the launcher
- Bloom
- Screen filters: CRT, Scanlines, LCD, with an option for menus only
- Look Spring Override, per player
- Weapon Reverb
- Custom Music, with Keep Song and a volume slider
- All Music: any of the game's songs in a match
- Custom crosshair: style, color, size, opacity or your own image
- Loadout Restrictions: Hammers, Bullet, Energy, Explosive or Scorpion only
- Medals in solo matches
- Demo on/off on the title screen
- Unlocks: All Levels, All Skins
- Cheats: All Characters, All Weapons, Unlimited Ammo, Extra Modes,
  Infinite Health, Moon Jump, Rapid Fire, Infinite Time. F2 opens them
- Skip the boot screens and the level fly-through
- Add to Steam from the launcher, with artwork
- Controller Pak saves as .mpk files, one per player
- crash_log.txt generates upon crash

### Changed
- The Cheats menu moved from the main menu into the settings (F2). The
  Credits item went with it
- The pause menu's selection is easier to see
- Clear Menu Panels: no scanlines on the menu panels (can be turned off)

### Fixed
- Co-op Frag Tag trials could never be won (the bug Acclaim fixed in the
  1.1 cartridge)
