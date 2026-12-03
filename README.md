# Vulkan instance-scene renderer

An independent Vulkan-only Android ARM64 renderer. Scene input is a small
JSON array of renderable instances; the renderer does not require .rbxl,
.rbxlx, .rbxm, or .rbxmx files and does not initialize Roblox.

## Instance scenes

The default scene is app/src/main/assets/scene/instances.json. Edit this file
to change the scene, then rebuild the APK. Format and limits are documented in
docs/INSTANCE_SCENE_FORMAT.md.

Supported primitives are Block, Sphere, and Cylinder. Each instance has
its own world position, full size, Euler rotation, RGB color, roughness, and
metallic value. Android parses the JSON and passes packed instance records
through JNI. Native code transforms the geometry into world space, transforms
normals using inverse scale, combines all generated vertices, and uploads one
Vulkan vertex buffer. The main pass and shadow pass use the same geometry.

The current input is deliberately small and explicit. It is not a general
Roblox DataModel serializer: arbitrary MeshPart/UnionOperation meshes,
hierarchy transforms, textures, decals, terrain, scripts, physics, and Roblox
property semantics are not imported.

## Rendering

The renderer uses Vulkan 1.0-compatible graphics pipelines with:

- Cook-Torrance direct lighting using GGX distribution, Smith geometry, and
  Schlick Fresnel.
- Per-instance roughness and metallic inputs.
- A directional depth/strength shadow target with weighted 3×3 PCF.
- An analytic Rayleigh/Mie-style sky with a sun disc and horizon haze.
- Hardware MSAA when supported by the selected color and depth formats.
- Android FIFO presentation and a live FPS / display-refresh overlay.

The lighting is an independently implemented Roblox-inspired approximation.
It is not identical to Roblox's renderer and does not claim to reproduce its
private engine pipeline.

## Supplied Roblox archives

The supplied client archive contains packed GLSL ES and Vulkan mobile shader
libraries. The Vulkan pack contains engine-specific compiled program variants,
not a portable set of standalone material shaders. Their descriptor layouts,
constant buffers, textures, light-grid inputs, and render-graph dependencies
are not present in this app. The ARM64 archive contains libroblox.so and
support libraries, not a drop-in standalone renderer.

The renderer does not bundle or load those proprietary binaries or copy their
shader modules. The archives were useful for identifying the broad categories
of rendering systems the independent implementation should approximate.

## Android build

GitHub Actions compiles the GLSL files to SPIR-V and assembles the ARM64 debug
APK. Shader assets are generated during the workflow under
app/src/main/assets/vulkan/.

## Known limits

- At most 512 instance records and 250,000 generated vertices per scene.
- Opaque primitive geometry only; no imported arbitrary triangle meshes yet.
- One directional shadow map, not a cascaded EVSM/local-light shadow system.
- No original Roblox light grid, environment probes, cubemaps, material maps,
  HDR post-processing, SSAO, bloom, or depth of field.
- No Roblox engine bootstrap and no use of libroblox.so.

Build and device verification must pass before treating an APK as ready.
