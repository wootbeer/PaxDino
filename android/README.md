# Android build

How to build the Android version (status and decisions in [PLAN.md](PLAN.md)). The app is
SDL's `SDLActivity` hosting the game, built by Android Studio from the repo-root
`CMakeLists.txt` as `libmain.so`. Like the Windows and Linux builds, the APK carries the
compiled game code but no ROM: the build fails if a file in it is named or headed like an N64
ROM.

## One-time setup

1. **Build the Windows version first, with the ROM in place** ([BUILDING.md](../BUILDING.md)),
   in `C:\dev\trwrecomp`. The Android build uses two things from it:
   - the files made from the ROM: `RecompiledFuncs\` and `rsp\aspMain.cpp`;
   - `file_to_c.exe`, a build tool in the desktop build folder (`build\`).

   The same checkout works for both: no second clone needed.

2. **Android Studio, SDK Manager, SDK Tools** (tick "Show Package Details"):
   NDK **28.2.13676358** and CMake **3.31.6**.

3. **`android\local.properties`** (Android Studio makes it with `sdk.dir`; it isn't
   committed). Add the desktop build folder, with forward slashes:

       trw.hostToolsDir=C:/dev/trwrecomp/build

   (`local.properties.example` shows the whole file.)

## Build and run

Open the `android\` folder in Android Studio, let the Gradle sync finish, pick the device
(USB debugging on), press **Run** (the green play button). The first build takes a while.

After that: `git pull`, run the Windows rebuild if the game code changed (it regenerates
`RecompiledFuncs\`), then Run.

From a terminal instead: `.\gradlew assembleDebug` in `android\` (the APK lands in
`app\build\outputs\apk\debug\`).

Needs Android 9 or newer, 64-bit ARM, and Vulkan with descriptor indexing.

The ROM is picked in the launcher: **Load ROM** opens the system file picker (.z64, .v64 or
.n64). It's checked like on PC and kept in the app's private storage, which is left out of
backups and device transfers.

Touch controls (`TouchControlsView.java`, `src/android/touch_controls.cpp`), shown unless a
controller is connected:

- In a match: the left side is a move stick wherever your thumb lands, and dragging on the right
  side looks around (dragging from FIRE looks too). FIRE, JUMP, ALT (the weapon's second
  function), L, the weapon arrows, START (pause) and MENU (the settings).
- In the menus: a stick bottom left, A, B, C-up, L, Z, R, START and MENU. Tapping anywhere else
  goes to the game as the mouse, so menu items can be tapped.
- The **Touch** tab: On-screen Controls (Auto, On, Off), Look Speed, Button Size, Button Opacity.

Back (the system one) is Escape: pause in a match, back in the menus.

Netplay works as on PC (the launcher's **Netplay**), with PCs and other phones. The game runs
the same on both: the recompiled code's float-to-int conversions give what x86 gives
(`lib-patches/N64Recomp/0003`), the stick is converted without sin/cos/atan2
(`lib-patches/N64ModernRuntime/0007`), the field of view without tan/atan
(`src/game/extras.cpp`), and nothing is fused into FMAs (`-ffp-contract=off`,
`cmake/Android.cmake`). Join codes and public games go through `PaxDinoActivity.httpGet`
(Android has no curl). Touch drives this phone's player; its look drag goes with the
controller read like the mouse's. **CHAT** in the top right corner (`ChatButtonView.java`; the Touch tab's Chat Button hides
it) opens the chat
with the on-screen keyboard (the chat box is low on the screen as on PC, and moves up above the keyboard while typing); a
controller's left stick click does too (the Chat binding, Controls tab). Text boxes show the
keyboard when focused (`lib-patches/RecompFrontend/0029`).

Custom GPU drivers (Snapdragon / Adreno only), such as Mesa's Turnip: on the **Graphics** tab,
**GPU Driver** > **Install Driver** takes a driver's .zip (the kind AdrenoTools-style releases come
in, with a meta.json) or a lone .so. It's installed into the app's storage
(`gpu_drivers/NAME/`) and picked at the next start. **Remove Driver** takes away the one picked:
it goes from the list at once (`lib-patches/RecompFrontend/0031`) and is deleted then, or at the
next start if it's the one running (the button is `lib-patches/RecompFrontend/0030`). The driver is opened with libadrenotools
(`src/android/android_gpu.cpp`, `src/android/gpu_driver/`, `GpuDriverInstaller.java`) and its
`vkGetInstanceProcAddr` handed to plume (`lib-patches/plume/0014`). If a start with it doesn't
get as far as the game's graphics, the next start goes back to the phone's own driver and says
so. The APK ships libadrenotools' hooks (`libhook_impl.so`, `libmain_hook.so`) uncompressed
(`useLegacyPackaging`).

Hidden on Android: Add to Steam, Open Music Folder, Open Mods Folder, Window Mode (always full
screen) and Restart (an app can't start itself again from native code: close PaxDino and open
it again for a setting that needs it). Leave Game in netplay closes the app too.

## Release build

Signed with your own release key, so updates install over each other (by hand or with
Obtainium, which takes the APK from the GitHub release). Every release must be signed with the
same key and have a higher `versionCode` (`app/build.gradle.kts`, with `versionName` the same
as the PC release).

One-time: make the key with the `keytool` that comes with Android Studio, outside the repo,
and back up the `.jks` file and its password (a lost key means users have to uninstall to
update):

    mkdir C:\keys
    & "C:\Program Files\Android\Android Studio\jbr\bin\keytool.exe" -genkeypair -v -keystore C:\keys\paxdino-release-key.jks -alias paxdino -keyalg RSA -keysize 4096 -validity 36500

Then copy `keystore.properties.example` to `keystore.properties` here and fill in the
passwords (gitignored).

Each release, in `android\`: `.\gradlew assembleRelease`. The APK is
`app\build\outputs\apk\release\PaxDino-<version>-android.apk`; attach it to the GitHub release
with the PC builds. A debug build (Run) is signed with Android Studio's debug key, so the
release APK won't install over it: uninstall the debug build first (that also removes its
settings, saves and the stored ROM).

## Logs

After a crash the next start offers to share the log, and the app icon's long-press menu has
**Share log**: one text file with the device, the app's version, and the latest and previous
run's `log.txt` and `crash_log.txt`.

The game's output also goes to logcat with the tag `PaxDino`:

    adb logcat -s PaxDino

A native crash's full report (logcat cuts some of it):

    adb shell dumpsys dropbox --print data_app_native_crash

## Layout

- `app/src/main/java/org/libsdl/app/`: SDL's Java sources, unmodified, from SDL 2.32.10
  (zlib license, `licenses/SDL2.txt`). Must match the SDL version in `cmake/Android.cmake`.
- `app/src/main/java/io/github/wootbeer/paxdino/`: the activity, the file picker and log
  sharing.
- `cmake/Android.cmake`, `cmake/CrossCompile.cmake`, `cmake/android/` (repo root): the Android
  side of the native build. `src/android/`: the Android-only native code.

## Vulkan validation (testing aid)

To have Khronos' Vulkan validation layer check what RT64 sends the GPU driver, add
`trw.vulkanValidation=true` to `android\local.properties` and press Run. The debug APK then
carries the layer (about 22 MB, downloaded once and checked against a fixed SHA-256). Then turn
on Android's GPU debug layers for the app (phone plugged in, `adb` from the SDK's
`platform-tools`):

    adb shell settings put global enable_gpu_debug_layers 1
    adb shell settings put global gpu_debug_app io.github.wootbeer.paxdino
    adb shell settings put global gpu_debug_layers VK_LAYER_KHRONOS_validation

Restart the game; the layer's reports go to logcat (search for `Validation`). To turn it off:

    adb shell settings delete global enable_gpu_debug_layers
    adb shell settings delete global gpu_debug_app
    adb shell settings delete global gpu_debug_layers
