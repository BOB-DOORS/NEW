# Native Renderer Host

An experimental Android host scaffold for studying native-renderer integration. This repository currently builds a diagnostic APK; it is **not** a Roblox client, does not launch Roblox experiences, and does not initialize the Roblox renderer.

## Current build

GitHub Actions builds an ARM64-compatible Android debug APK and uploads it as the `renderer-host-debug` artifact. The public build intentionally contains **none** of Roblox's proprietary application code, assets, or native libraries.

The app provides:
- A real Android `SurfaceView` with surface lifecycle reporting.
- An Android Storage Access Framework folder picker. Select the `native-renderer` folder under Downloads.
- Persistent read access to the selected folder.
- Verification of the expected eight filenames and their ELF64, little-endian, AArch64 machine headers.

The folder scan is a file-presence and architecture check. It does not load those files into the app or prove their dynamic dependencies are satisfied.

## Why renderer startup is not wired yet

The supplied startup analysis shows that the original app performs a coordinated Java/native bootstrap: native settings and FMOD setup, global initialization, construction of `InitParams`, a required non-null asset-folder path, app-bridge initialization, surface setup through `StartAppParams`, and a separate game-start call using `StartGameParams`.

Simply calling `System.loadLibrary("roblox")` is not equivalent to that process. The app deliberately stops before invoking the proprietary JNI startup interface rather than sending incomplete parameter objects to the native engine. See [the bootstrap notes](docs/BOOTSTRAP_NOTES.md).

## Native components

The expected library names are listed in the diagnostic app. Official Roblox binaries and content are excluded from this public repository. Only incorporate native components into a build when you have the rights to use them in that application.

## Build

The workflow installs JDK 17, Android SDK Platform 36 and Gradle 9.6.0, then runs:

```sh
gradle --no-daemon :app:assembleDebug
```

The output is `app/build/outputs/apk/debug/app-debug.apk`.

## Project status

- [x] Android Gradle project
- [x] ARM64-only app configuration
- [x] Downloads folder picker and ARM64 ELF verification
- [x] Surface lifecycle host
- [x] GitHub Actions debug-APK build
- [ ] Compatible application bootstrap
- [ ] Renderer initialization
- [ ] Scene rendering and input integration

A successful APK build only verifies the Android host project. It does not verify native engine initialization or rendering.
