# Releasing

PaxDino can't be built on GitHub: the build needs your own ROM, and the ROM never goes there.
So the downloads are built on a PC, and GitHub only signs the Android APK, with a key kept in the
repository's secrets. A release has:

- `PaxDino-<version>-windows.zip` (built on Windows with `tools/package-windows.ps1`)
- `PaxDino-<version>-linux.tar.gz`
- `PaxDino-<version>-android.apk` (signed by the Sign Android APK workflow)

To release:
1. Put the new version's section in `CHANGELOG.md` and commit it.
2. Build the Windows zip, the Linux tarball and the Android APK. The APK comes from
   `./gradlew assembleRelease` in `android/` with no `keystore.properties`, so it's named
   `PaxDino-<version>-android-unsigned.apk`.
3. Make a draft release for the version's tag (as `v0.1.13`) with the three files attached and the
   version's changelog section as its notes.
4. Push the tag (`git push origin v0.1.13`). The Sign Android APK workflow then swaps the unsigned
   APK for the signed `PaxDino-<version>-android.apk`. It can also be run from the Actions tab
   (Sign Android APK > Run workflow) with the tag.
5. Once the signed APK is on the draft, publish it.

## The Android signing key
Android only installs an update signed with the same key as the app already installed. Releases
are signed with one key. Builds you make yourself use the debug key, unless you set up
`android/keystore.properties` (see `android/keystore.properties.example`).

Keep a copy of `paxdino-release.jks` and its password somewhere safe, and never commit it
(`.gitignore` blocks `*.jks`). If it's lost, no later release can update an installed app: everyone
would have to uninstall (losing their settings and saves) and install again.

The secrets: on GitHub, the repository's Settings > Secrets and variables > Actions > New
repository secret, four times:

| Secret | Value |
|---|---|
| `PAXDINO_KEYSTORE_BASE64` | the keystore file in base64 (below) |
| `PAXDINO_KEYSTORE_PASSWORD` | the password |
| `PAXDINO_KEY_ALIAS` | `paxdino` |
| `PAXDINO_KEY_PASSWORD` | the password again |

The file in base64, on Windows (it goes to the clipboard):
```
[Convert]::ToBase64String([IO.File]::ReadAllBytes("paxdino-release.jks")) | Set-Clipboard
```
On Linux: `base64 -w0 paxdino-release.jks`.

If `PAXDINO_KEYSTORE_BASE64` is missing, the workflow fails rather than attach an unsigned APK.

To make the key (once; a new key can't update installs signed with the old one). `keytool` comes
with Java (for example Eclipse Temurin, or Android Studio's `jbr\bin` folder):
```
keytool -genkeypair -keystore paxdino-release.jks -alias paxdino -keyalg RSA -keysize 4096 -validity 10000 -dname "CN=wootbeer"
```
It asks for a password. Use the same one for the key when asked, or press Enter to reuse it.

## Obtainium
In Obtainium, add the app with `https://github.com/wootbeer/PaxDino`. It finds the APK in each
release and offers each new one as an update.
