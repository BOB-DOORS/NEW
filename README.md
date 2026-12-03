# Vulkan Renderer Host — Gray Cube Test

A Vulkan-only Android ARM64 rendering experiment. The current test scene is a
single uniform-gray cube rendered through an Android ANativeWindow,
VK_KHR_android_surface and VK_KHR_swapchain. It contains no OpenGL ES/EGL path.

## Build

GitHub Actions compiles GLSL to SPIR-V, then builds the ARM64 Android APK
with the Android NDK and CMake.

## Roblox shader values inspected

The supplied official APK contains `assets/shaders/shaders_glsles3.pack`.
The extracted PBR shader text contains these numeric coefficients:

- Specular roughness mapping: `0.089000001549720764 + green * 0.91100001335144043`
- Environment reflection LOD multiplier: `1.5882352590560913`
- Light-map contribution multiplier: `120.0`
- BRDF fit A: `(-1.0, -0.0275, -0.572, 0.022)`
- BRDF fit B: `(1.0, 0.0425, 1.04, -0.04)`
- BRDF fit exponent: `-9.28`
- BRDF fit output scale: `(-1.04, 1.04)`
- Dielectric F0 term used by the shader: `0.04`

The Vulkan test shader uses these extracted coefficients in an independently
written approximation. The official shader's `plasticRoughness` is a runtime
member of `PartMaterialConsts`; its default value is not baked into this pack.
Because the gray cube has no specular map, the demo supplies a synthetic green
channel value of 0.5. That test input is not claimed to be Roblox's default.

The 120.0 multiplier belongs to the official LightMapTexture contribution.
This isolated cube has no Roblox light-grid textures, so that path is documented
but not sampled. The environment LOD factor is used to drive a simple analytic
environment approximation, not an actual Roblox prefiltered cubemap.

## Viewport and geometry

The scene mesh is a 2×2×2 cube with a single gray albedo on all six faces.
A centered 16:9 viewport is used to avoid an ultra-wide layout making the
preview appear stretched. The Vulkan surface outside that viewport is cleared
to the background color.

## Scope

This is an independent Vulkan renderer test, not the original Roblox renderer.
The official Android binary inspected in this task imports EGL/GLES symbols,
and this app does not initialize `libroblox.so`. It does not yet implement
Roblox's complete material system, environment/terrain textures, shadows,
light-grid, tone mapping, post effects or scene formats.
