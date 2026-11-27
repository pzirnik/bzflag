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
