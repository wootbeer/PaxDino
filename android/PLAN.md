# Android port: plan

Status: the plan as it was made (2026-12-17). Since then the port has run on devices, and
netplay on Android came in 0.1.11 (with PCs and other phones); android/README.md describes it
as it is now.

## Decisions

- **Base: the owner's other Android ports** (Worms Armageddon, Sin and Punishment, BattleTanx),
  reused where it fits: `android/`, `cmake/Android.cmake`, `cmake/CrossCompile.cmake`,
  `cmake/android/`, `src/android/` (startup, file picker) and the Android library patches,
  with their Mali, Adreno and Samsung fixes.
- **One checkout** for PC and Android. All Android code is behind `ANDROID` / `__ANDROID__`
  or `CMAKE_CROSSCOMPILING`; the desktop build is unaffected.
- **Ship the compiled game code in the APK**, no ROM (the build checks); the ROM is picked in
  the launcher (Load ROM, the system file picker).
- **Netplay off on Android** for now (hidden in the launcher). Also hidden: Add to Steam and
  Open Music Folder.
- **Restart** (after changing a setting that needs it) closes the game on Android; open it
  again.
- **Touch controls written for this game** (not taken from the other ports): a Java overlay
  (`TouchControlsView`) sends its buttons, stick and look drag to `src/android/touch_controls.cpp`;
  `fps_controls.cpp` adds them to port 1's read. The stick is the C buttons in a match (as the
  keys) and the N64 stick in the menus; the look drag turns the view like the mouse (Look Spring
  Override applies), at its own Look Speed. The game says which layout to show (hidden, menus,
  match); in the menus a touch on no button goes through to SDL, which makes it a mouse click.

## Toolchain

Android Gradle Plugin 9.3.2, Gradle 9.5.0, NDK r28c (28.2.13676358), SDK CMake 3.31.6,
`compileSdk`/`targetSdk` 35, `minSdk` 28, `arm64-v8a` only, `ANDROID_STL=c++_shared`, debug
builds `RelWithDebInfo`. SDL 2.32.10 and FreeType 2.13.3 built from source. App id
`io.github.wootbeer.paxdino`.

## Library patches added for Android

Renumbered after this repo's own (the submodules are at the same commits as the other ports):

- N64Recomp 0003: float-to-int as on x86, on ARM64.
- plume 0002-0013: scissor and clear-rect clipping, Vulkan memory model, descriptor pool,
  the window after the app comes back from the background, read-only depth, skipping
  pipelines that failed (Mali), shaders without non-uniform indexing, texture limits in the
  log, present wait only if the loader has it (Samsung), pipeline cache.
- rt64 0008-0021: host tools, the Android window, user paths, swap chain format, ubershader
  for dithered alpha compare, skipping draws without a pipeline, device summary in the log,
  frame timings in the log, no Render to RAM on older Adreno drivers.
- RecompFrontend 0021-0026: the Android window, app folder, swap chain format, no window mode
  or mods-folder button, lighter graphics defaults (2x resolution, the game's own frame rate,
  no MSAA).

Native code: `src/android/android_startup.cpp` (logcat and log.txt, tag `PaxDino`; the window
for plume after the background; app storage as the working directory),
`src/android/nfd_android.cpp` (file dialogs through the document picker). The crash handler
walks the stack with `_Unwind_Backtrace` (bionic's `backtrace()` is API 33+).

## Speed

- Graphics presets on Android: no downsampling, no MSAA, the game's frame rate (the PC's
  Modern preset made a Retroid Pocket 6 draw at 8x and 120 Hz).
- Performance hints (`src/android/perf.cpp`, from the Worms port): Android is told which threads
  a frame needs and how long frames take, and the log gets the frame rate every 10 seconds.
- The loading screen shows the first start's shader compiling; later starts use the pipeline
  cache.

## GPU drivers

- Graphics > GPU Driver: the phone's own or an installed one (Turnip and the like, Adreno only),
  with Install Driver. Loaded with libadrenotools before the renderer starts; plume's volk takes
  the driver's vkGetInstanceProcAddr (lib-patches/plume/0014). A crash guard file
  (`gpu_drivers/trying`) drops a driver that doesn't get the game's graphics going.

## Next

1. Try it on a device: Load ROM, a match with a controller and with touch, saves, the Touch
   tab.
2. Tune the touch layout and Look Speed from that.
3. Try a Turnip driver on a Snapdragon device: install, the restart, the game with it, and the
   fallback after a driver that fails.
4. Maybe later: netplay on Android, a way to add custom music, touch drag to scroll the menus.
