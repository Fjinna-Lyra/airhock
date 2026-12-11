# Android client

Touch front end for the authoritative air hockey server. It shares
`protocol.h` and `net.c` with the desktop client and renders with raylib.

There is no Gradle project. The `Makefile` compiles the native library with the
NDK, packages `AndroidManifest.xml` with `aapt2`, and signs the APK with
`apksigner`.

## Requirements

- Android SDK with platform 36 and build-tools (paths are set in the Makefile)
- Android NDK r27 at `/opt/android-sdk/ndk/27.0.12077973`
- `make`, `zip`, `keytool`, and optionally `adb`
- raylib 6.2 Android static libraries, already in
  `third_party/raylib/lib/{arm64-v8a,x86_64}`

Override `ANDROID_SDK`, `ANDROID_NDK`, or `ANDROID_BUILD_TOOLS` if your
installation is elsewhere.

## Build

```sh
make SERVER_IP=192.168.1.50 SERVER_PORT=5000
```

`SERVER_IP` must be an address the phone can reach; it is compiled into the
app. The default is `10.179.74.130:5000`. Output: `airhockey.apk`.

Changing `SERVER_IP` or `SERVER_PORT` regenerates `build/ah_config.h` and
rebuilds the affected objects automatically.

## Install

```sh
make install
make run
```

or:

```sh
adb install -r airhockey.apk
adb shell am start -n com.example.airhockey/android.app.NativeActivity
```

## Controls

Four on-screen arrow buttons below the table drive the paddle. Multi-touch is
supported, so two directions can be held at once for diagonal movement. The
app is locked to portrait and declares only the `INTERNET` permission.

## Layout

The renderer uses the real display size (`InitWindow(0, 0, ...)`) and preserves
the 600x1000 world aspect ratio. The scoreboard is at the top, the table fills
the middle, and the D-pad occupies the bottom.
