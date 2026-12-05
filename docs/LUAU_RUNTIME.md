# Embedded Luau runtime

The app links the official open-source Luau language implementation as a Git
submodule:

- Upstream: https://github.com/luau-lang/luau
- Pinned commit: `5d0e79e61d11ac01888802afabf2476d4e18a0f4`
- License: MIT (see `third_party/luau/LICENSE.txt`)

The Android CMake build enables only the Luau VM and compiler libraries needed
by the app. The GitHub Actions checkout uses recursive submodule checkout.

At startup, the native bridge compiles and executes a typed Luau smoke-test
chunk and checks its return value. This confirms the compiler, bytecode loader,
VM, and JNI bridge are linked into the Android library.

## Current boundary

This commit does not implement Roblox's DataModel or service APIs. In
particular, `Instance.new`, `Workspace`, `Players`, `Humanoid`, physics,
signals, replication, character control, GUI instances, and RBXL script
execution are not available yet. A Luau VM alone cannot execute Roblox
PlayerScripts or CoreScripts because those scripts expect engine services and
object semantics that this independent runtime has not implemented.

No Roblox APK binaries, compiled shader packs, Studio plugin packages, or
proprietary Roblox scripts are copied into this repository.
