# BZFlag for Meta Quest (Android)

Work in progress: port of the BZFlag client to Meta Quest, first as a flat
window (SDL2 + gl4es), then as native VR via OpenXR.

## Requirements
- Android SDK, NDK r29, CMake 3.31.6, JDK 17. `~/Android/env.sh` sets the paths.
- A Quest in developer mode, connected via USB (`adb devices`).

## Build
```sh
. ~/Android/env.sh
android/fetch-deps.sh     # download SDL2, gl4es, GLU, c-ares, curl, mbedTLS
android/build-deps.sh     # cross-compile them into android/deps/arm64-v8a
cd android && ./gradlew assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

## Release build
```sh
cd android && ./gradlew assembleRelease
# -> app/build/dist/bzflag-quest-<versionName>.apk
```
Signed with the key from `~/Android/keys/keystore.properties` (`storeFile`,
`storePassword`, `keyAlias`, `keyPassword`; another file with
`-PbzflagKeystore=<file>`). Keep the key: updates must be signed with the same
key, otherwise players have to uninstall first (losing their settings).
Debug builds use the same key when it exists, so both install over each other;
without it both fall back to the debug key.
Raise `versionCode` / `versionName` in `app/build.gradle` for each release.
Installation for players: `INSTALL-QUEST.md`.

## Layout
- `CMakeLists.txt` - builds the BZFlag client from `../src` as `libbzflag.so`
- `config/bzf_android_config.h` - replaces the autotools `config.h`
- `include/GL/glew.h` - GLEW stand-in; gl4es exports all GL functions directly
- `app/src/main/java/.../BZFlagActivity.java` - SDLActivity subclass: sets
  `HOME`, extracts the game data from the APK assets, initialises c-ares
- `app/src/main/cpp/android_glue.cxx` - JNI glue, stdout/stderr -> logcat

## Logs
```sh
adb logcat -s BZFlag:* BZFlag-stdout:* SDL:* AndroidRuntime:E
```

## Flat-mode controls (Quest pointer)
- Point at a menu entry to select it, trigger to activate it.
- Click a menu title to go back; click anywhere (when not in a game) to open the main menu.

## Testing aids
- Extra command line arguments and environment variables at launch, e.g. join
  a server directly:
  `adb shell am start -n org.bzflag.quest/.BZFlagActivity --es args "me@192.168.1.10:5154" --es env "NAME=VALUE"`
- Capture the left eye image of the next frame (to inspect the VR rendering
  without wearing the headset):
  ```sh
  adb shell run-as org.bzflag.quest touch files/capture.request
  adb exec-out run-as org.bzflag.quest cat files/capture.ppm > eye.ppm
  ```
- Keep the headset rendering while it is not worn (proximity sensor off), and
  back to normal afterwards:
  `adb shell am broadcast -a com.oculus.vrpowermanager.prox_close`
  `adb shell am broadcast -a com.oculus.vrpowermanager.automation_disable`
- gl4es on the desktop (same translation layer, without VR) to compare
  rendering: build `third_party/gl4es` with CMake for the host and start the
  desktop client with `LD_LIBRARY_PATH=<dir with libGL.so.1>` and
  `SDL_VIDEO_GL_DRIVER=<dir>/libGL.so.1` (SDL loads libGL itself).
