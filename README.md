# Vulkan Renderer Host — Gray Cube + Shadow Test

An independent Vulkan-only Android ARM64 renderer. This test scene draws a
uniform gray cube above a baseplate, with a live shadow map, 2× MSAA, and an
on-screen FPS counter. The viewport uses the actual swapchain width/height,
not a hard-coded aspect ratio.

## Build

GitHub Actions compiles the main PBR shaders and shadow depth shaders to SPIR-V,
then builds the ARM64 APK with the Android NDK and CMake.

## Roblox shader-pack investigation

The supplied mobile APK contains:
- `assets/shaders/shaders_glsles3.pack`: 25 top-level pack entries and 1,144
  embedded GLSL ES shader-source markers in the scanned file.
- `assets/shaders/shaders_vulkan_mobile.pack`: 26 top-level pack entries and
  1,766 SPIR-V module signatures in the scanned file.

These are broad engine shader collections, not one set of shaders that can be
attached to the cube. They contain post-processing, selection, profiler,
voxel/terrain, compute, UI, and material/shadow programs with different
descriptor layouts and engine runtime inputs.

The PBR shader path exposes these numeric coefficients:
- Specular roughness mapping: `0.089000001549720764 + green * 0.91100001335144043`
- LightMap contribution multiplier: `120.0`
- BRDF fit A: `(-1.0, -0.0275, -0.572, 0.022)`
- BRDF fit B: `(1.0, 0.0425, 1.04, -0.04)`
- BRDF fit exponent: `-9.28`
- BRDF fit lower N·V: `0.0001`
- BRDF fit output scale: `(-1.04, 1.04)`
- Environment roughness LOD factor: `5.0`

The extracted PBR fragment samples a two-channel shadow texture (stored depth
and strength), computes `step(storedDepth, projectedDepth)`, scales it with
`clamp(CB0[29].z + CB0[29].w * abs(projectedDepth - 0.5), 0, 1)`, and multiplies
by the skylight visibility channel. The current shader ports that attenuation
equation and keeps a 3×3 PCF filter, but uses documented test values for the
runtime CB0 terms and neutral skylight visibility because the original runtime
constant buffer and light-grid texture are not supplied.

## Rendering changes

- Single gray 2×2×2 cube and a 12×12 baseplate.
- 1024×1024 depth-backed shadow target; shadow updates every frame.
- 3×3 PCF depth/strength comparison to render a visible floor shadow.
- Vulkan 2× MSAA color/depth render targets when the selected formats support it; otherwise a correct single-sample swapchain render pass is used.
- Projection uses the real swapchain aspect ratio; no fixed 16:9 viewport.
- Native render-loop FPS displayed on screen.
- The app does not require MSAA support. The FPS overlay reports the selected sample count.

## Scope

The renderer implements the shader stages required by this cube scene:
surface PBR, shadow depth, shadow comparison/filter, and MSAA resolve. It does
not port every original Roblox shader program or variant. The remaining pack
entries depend on engine subsystems such as 3D light grids, voxel/terrain
buffers, environment cubemaps, UI descriptor sets, post-processing targets,
and original constant buffers.

This is not the official Roblox renderer. It does not initialize
`libroblox.so`; key lighting and the analytic environment approximation are
standalone. Runtime material constants, original EVSM preprocessing and blur
kernels, actual light-grid textures, and the full native render graph remain
outside this prototype.
