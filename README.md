# Vulkan Roblox-style PBR renderer

An independent Vulkan-only Android ARM64 scene renderer. The demo draws a gray
plastic-style cube over a baseplate, with a sky backdrop, directional lighting,
a filtered shadow map, hardware MSAA when the selected formats support it, and
a live FPS / active-refresh overlay.

## Build

GitHub Actions compiles the Vulkan shaders to SPIR-V and builds the ARM64 APK
with the Android NDK and CMake.

## Roblox mobile shader-pack work

The supplied mobile APK includes GLSL ES and Vulkan shader packs. The extracted
PBR fragment shader uses a two-channel shadow texture and the following
visibility equation:

`(1 - step(storedDepth, receiverDepth) * clamp(CB0[29].z + CB0[29].w * abs(receiverDepth - 0.5), 0, 1) * storedStrength) * skylightVisibility`

The current Vulkan fragment shader ports that comparison and attenuation
shape, including the extracted albedo-squared lighting structure, exposure
mapping, roughness mapping and BRDF-fit coefficients. The demo adds slope bias
and weighted 3×3 PCF to stabilize its generated shadow map.

The extracted material shader expects runtime constant buffers, diffuse and
specular textures, a light map, a skylight grid, and a prefiltered environment
cube. This sample scene does not have those Roblox runtime resources, so
lighting, skylight, environment reflection, and the CB0 terms are documented
test inputs rather than claimed Roblox defaults.

The APK's packs also contain EVSM blur/copy/remap/clear programs. Their full
engine render graph and runtime resource setup are not reproduced in this demo.

## Rendering

- Gray 2×2×2 cube and 11×11 baseplate.
- Blue sky backdrop and higher three-quarter camera angle.
- 1536×1536 shadow target with depth/strength output, slope bias, and weighted
  3×3 PCF filtering.
- Hardware 2× MSAA when available; 4× is accepted if 2× is not exposed;
  otherwise a valid 1× render pass is used.
- Surface-format selection checks the actual Vulkan format sample masks plus
  the device's color/depth sample limits instead of rejecting the GPU at device
  selection.
- FIFO presentation follows the Android display refresh. The Activity requests
  the currently active display refresh rate and the overlay reports the FPS,
  selected MSAA count, and active Hz. There is no hard-coded 60 FPS limiter.
- Projection follows the live swapchain aspect ratio.

## Scope

This is not the official Roblox renderer and does not load or call
`libroblox.so`. It is a Vulkan implementation of selected shader math and
one small scene. Roblox's complete EVSM preprocessing/filtering, original
runtime constant buffers, actual light-grid textures, environment cubemap,
material textures, and engine render graph are still outside this prototype.
