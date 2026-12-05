# Rustudio shader source inventory and attribution

This document records the shader files found in the user-supplied
`Rustudio-Android-1.1.0.zip`. It is an attribution and provenance index only:
the original WGSL files are not copied into this renderer.

## Credits

- **Rustudio Android port:** GoyDevv — [GoyDevv/Rustudio-Android](https://github.com/GoyDevv/Rustudio-Android)
- **Original Rustudio project:** rustudio contributors — [rustudio-org/rustudio](https://github.com/rustudio-org/rustudio)
- **Original archive inspected:** `Rustudio-Android-1.1.0.zip`, version 1.1.0.

Please consult those repositories for their own current license notices, full
source, project history, and contributor credits. This renderer does not claim
ownership of Rustudio or Roblox shader work.

## Renderer WGSL files in the archive

The five files below are under `crates/rustudio-render/src/` in the supplied
archive. The roles are summarized from their own file headers and source.

| Original file | Role identified in the source | SHA-256 |
|---|---|---|
| `shader.wgsl` | Main viewport shader: sky, parts, lines, shadows, and final image; its header describes lighting as following Roblox Studio shaders and measurements | `f847f2cb140867004d0ec47bd39e22e3611564132857caf0d43b63330c53d4aa` |
| `clouds.wgsl` | Terrain cloud rendering; its header explicitly describes a port of Studio `Clouds*FS` programs from packed shader libraries | `0b277b036c2438ce9b5a4a68b248bfb3c6d566fe7bd08f4022cceda2ce27baad` |
| `env_probe.wgsl` | Environment-probe fill, face blit, downsample, and convolution passes | `210ff035f70bfa9b87faebaa8499fda703134a3fd69624ce0dcd2324e529433e` |
| `postfx.wgsl` | Post-processing including depth of field, bloom, sun rays, radial blur, and related filters; its header identifies it as a port of Roblox Studio 0.748's `shaders_glsl3.pack` | `f1e4f6da0cae5b903faa007acf0c48436a82e45975f3271335b3d35de67a4060` |
| `postfx_depth.wgsl` | Depth-reading helpers and depth-aware post-processing entry points | `b5c8107e193517974815e7bca26e082b63331a8f211beeaf709cc6d85440cf8b` |

## Additional WGSL files

The archive also contains root-level shader copies and the vendored egui-wgpu
UI shaders. The root-level copies are not byte-identical to all render-crate
files; the checksums below identify the exact archive contents.

| Original file | Role / relationship | SHA-256 |
|---|---|---|
| `src/shader.wgsl` | Root-level viewport shader copy; differs from `crates/rustudio-render/src/shader.wgsl` | `ab0b69ed49cb8ac9616d023a3ff5a0937b00013673078011b039725cc2645e09` |
| `src/clouds.wgsl` | Root-level cloud shader copy; differs from the render-crate copy | `12609dbee42e436b41f37ac49b29fc283a46532c92c67626ca1a6795efae3dbe` |
| `src/env_probe.wgsl` | Root-level environment-probe copy; byte-identical to the render-crate copy | `210ff035f70bfa9b87faebaa8499fda703134a3fd69624ce0dcd2324e529433e` |
| `vendor/egui-wgpu/src/egui.wgsl` | Vendored egui-wgpu UI shader; not a Roblox material / lighting shader | `3f29892e50fa5363a1945d0d969f130ab5b61add4280d9d711d7902499857a9f` |
| `vendor/egui-wgpu/src/texture_copy.wgsl` | Vendored egui-wgpu texture-copy shader; not a Roblox material / lighting shader | `b5f7873cceca89e13932ce8d32e487feed2124f414e9959fc7dbe4a5d33939c6` |

The archive contains these ten `.wgsl` files. This list is limited to WGSL
source files; it does not claim to enumerate compiled shader binaries or
shader-like code embedded in other source files.

## Licensing and provenance note

The supplied archive's root `Cargo.toml` sets the workspace license to
`GPL-3.0-or-later`. Its README explicitly says Rustudio-Android is not
dual-licensed under MIT and that `LICENSE-MIT` is retained for the original
upstream baseline notice. The same README identifies the Android project as
an independent project.

There is an important provenance inconsistency in the archive: `CREDITS.md`
says no Roblox Studio files are copied, while the headers of `clouds.wgsl`,
`postfx.wgsl`, and `shader.wgsl` explicitly describe ports or implementations
based on Roblox Studio shader packs and measurements. A GPL notice for the
Rustudio project does not, by itself, establish permission to redistribute
third-party Roblox-derived shader code.

For that reason this repository records attribution and the exact source paths
and checksums, but does not bundle, rename, strip comments from, or relicense
the Rustudio WGSL shader files. The Vulkan GLSL in this project is independently
authored and is not a byte-for-byte or translated copy of those files.
