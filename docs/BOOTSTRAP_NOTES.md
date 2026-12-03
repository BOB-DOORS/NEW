# Native bootstrap findings

These notes summarize the supplied Roblox Android startup-analysis files. They are not a replacement implementation of the proprietary application.

## Confirmed startup sequence

The analyzed Android app does more than load `libroblox.so`:

1. Its app-shell setup updates native settings and calls `FMOD.init(context)`.
2. It calls `NativeGLInterface.nativeGameGlobalInit()`.
3. It calls `NativeGLInterface.nativeUpdateAdapterInit()`.
4. It builds an `InitParams` object and calls `nativeAppBridgeV2InitWithParams(...)`.
5. It requires a non-null `PlatformParams.assetFolderPath`.
6. Once a valid Android `Surface` is available, it builds `StartAppParams` and calls `nativeAppBridgeV2StartAppWithParams(...)`.
7. Starting an actual game is a separate operation using `StartGameParams` and `nativeAppBridgeV2StartGameWithParam(...)`.

The platform parameter object includes the asset-folder path, DPI scale, viewport dimensions in millimetres, and touch/mouse/keyboard capability flags. The initialization parameter object also contains device parameters, base URL, user agent, device flags and other values.

## What this repository currently does

The app creates a real Android `SurfaceView`, reports its lifecycle, checks whether all eight expected ARM64 libraries are packaged, and can attempt to load them in-process.

It deliberately does **not** call the native startup methods. Calling a few JNI methods without the matching Java-side setup, callback implementations, model objects, settings, asset tree and lifecycle would not constitute a valid renderer bootstrap.

## Native-library handling

The official Roblox shared libraries are proprietary application components. They are not stored in this public repository. The GitHub Actions APK therefore builds as a diagnostic host with no Roblox native binaries bundled.

Only add native components to a build when you have the necessary rights to use and redistribute them in that build. Do not commit proprietary binaries or decompiled application code to this public repository.
