# Shader extraction and Vulkan scene implementation

## Source inspected

- `assets/shaders/shaders_glsles3.pack`
- `assets/shaders/shaders_vulkan_mobile.pack`
- `lib/arm64-v8a/libroblox.so`

The scans identified 25 top-level GLSL ES pack entries, 26 top-level mobile
Vulkan entries, 1,144 embedded GLSL source markers and 1,766 SPIR-V module
signatures. These are many engine-specific program variants, not a list of
drop-in interchangeable surface fragment shaders. The top-level identifiers
are recorded in `docs/ROBLOX_SHADER_INVENTORY.md`.

## Values recovered from the supplied PBR shader source

| Shader parameter | Value |
| --- | ---: |
| Specular roughness bias | 0.089000001549720764 |
| Specular-map green multiplier | 0.91100001335144043 |
| LightMap multiplier | 120.0 |
| BRDF fit A | (-1.0, -0.0275, -0.572, 0.022) |
| BRDF fit B | (1.0, 0.0425, 1.04, -0.04) |
| BRDF exponent | -9.279999732971191 |
| BRDF lower N·V bound | 0.0001 |
| BRDF output scale | (-1.04, 1.04) |
| Environment roughness mip factor | 5.0 |
| Dielectric F0 | 0.04 |

The extracted roughness mapping is `0.089000001549720764 +
(SpecularMapTexture.g * 0.91100001335144043)`. The BRDF fit applies
`A * roughness + B`, then uses the extracted exponent, N·V lower bound,
output scale and offset.

The renderer uses these extracted coefficients in an independent PBR
approximation. Its neutral specular green input and analytic environment are
test inputs, not original Roblox textures or material constant-buffer values.
The LightMap multiplier is documented but not applied to fabricated
LightMapTexture data.

## Shadow path

The original material shader samples a two-channel shadow texture. It compares
the stored R depth against projected receiver depth, then weights the
occlusion by the sampled G strength and a runtime factor derived from
`CB0[29]`. That runtime factor is not embedded as a universal numeric
default in the shader pack.

This scene implements a depth-backed 1024×1024 target, writes projected depth
and a strength channel, then performs a 3×3 PCF depth comparison in the
surface shader. The general depth/strength visibility shape is based on the
extracted shader path. The 3×3 filter, receiver bias, shadow-map resolution,
light direction and test strength are authored for this demo.

The original shader collection also names EVSM copy/remap/clear and vertical
blur utilities. This test renderer does not reproduce the full native EVSM
preprocessing/blur render graph or its complete engine-side runtime inputs.

## Scene and display

- Single uniform gray cube.
- 12×12 baseplate at Y=0; cube hovers 0.025 units above it.
- Shadow target updated before the main scene pass every frame.
- Vulkan 2× MSAA on both color and depth attachments, resolved into the
  single-sample swapchain image.
- The renderer requires the chosen device to expose 2× color and depth
  framebuffer sample support; it errors rather than silently downgrading.
- Projection aspect is derived from the actual swapchain extent. The previous
  fixed 16:9 center crop has been removed.
- FPS is counted in the native render loop and displayed by the Android UI
  at 2 Hz.

## Not implemented

- All 1,144 GLSL source variants and all 1,766 Vulkan SPIR-V module signatures.
- Exact native EVSM blur/filter render graph and runtime constant buffers.
- Original light-grid textures, environment cubemaps, material maps and
  lighting resources.
- UI shaders, profiler, selection, terrain/voxel compute, particles, and
  unrelated post-processing programs.
- Roblox engine bootstrap or `libroblox.so` initialization.

This milestone is a Vulkan renderer for a controlled cube/baseplate scene with
selected extracted PBR and shadow behavior; it is not a complete Roblox
renderer or full shader-library port.
