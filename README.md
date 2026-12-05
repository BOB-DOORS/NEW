# Offline Baseplate — standalone Vulkan Android renderer

The launcher opens directly into the locally bundled Baseplate scene. It does not launch the Roblox app, show Roblox login/home UI, or require an account or online game session.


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

The renderer uses Vulkan 1.0-compatible graphics pipelines with independently
written GLSL. The project-owned modules have clean names and no source comments:

- `aether_surface.vert` / `aether_surface.frag`: material and PBR shading.
- `umbra_shadow.vert` / `umbra_shadow.frag`: directional variance shadows.
- `stratus_atmosphere.vert` / `stratus_atmosphere.frag`: sky, sun, and clouds.

Camera interaction is enabled on Android: drag with one finger to orbit and
pinch with two fingers to zoom. The camera and sky use the same camera basis,
vertical field of view, and current Vulkan swapchain aspect ratio. The
projection scales pixels equally in both axes and recomputes its clip range
when zoom changes.

Rendering effects:

- Cook-Torrance direct lighting using GGX distribution, Smith geometry, and
  Schlick Fresnel, with per-instance roughness and metallic inputs.
- A directional variance-shadow map with a weighted 3×3 moment filter,
  slope-aware bias, and light-bleeding reduction. This is a compact VSM
  approximation, not Roblox's cascaded EVSM implementation.
- An aspect-correct, world-space atmospheric sky. Camera basis vectors,
  vertical field of view, and the sun direction are shared with the scene
  renderer, so the sky and sun no longer stretch independently on portrait
  displays.
- An animated procedural cloud layer using multi-octave value noise. This is a
  lightweight 2D cloud-shell approximation, not the original 3D cloud
  distance-field / advection pipeline.
- Analytic sky reflections for rough and metallic materials, plus an ACES-style
  filmic display curve.
- Hardware MSAA when supported by the selected color and depth formats.
- Android FIFO presentation, a live FPS / display-refresh overlay, and native
  touch-controlled orbit / pinch zoom.

The lighting is an independently implemented Roblox-inspired approximation.
It is not identical to Roblox's renderer and does not claim to reproduce its
private engine pipeline.

## Renderer feature inventory

The supplied Rustudio source identifies several distinct Studio-style
subsystems: core part lighting, sun-shadow cascades and EVSM filtering, terrain
clouds, environment-probe convolution, and post-processing (bloom, sun rays,
blur, depth of field, tone mapping, and color correction). This app does not
reuse Rustudio WGSL files. The relevant techniques are reimplemented
independently where practical:

| Subsystem | This renderer |
|---|---|
| Direct material lighting | GGX / Smith / Schlick PBR |
| Directional shadows | Single-map VSM with weighted 3×3 filtering |
| Sky and sun | Aspect-correct world-space atmosphere, sun disc, and lightweight shafts |
| Clouds | Animated procedural 2D noise layer |
| Environment reflections | Analytic sky reflection; no cubemap probe yet |
| Tone mapping | ACES-style curve in the material and sky shaders |
| Cascaded EVSM, cloud-volume advection, probe convolution | Not implemented |
| Bloom, depth of field, SSAO, full sun-ray post-processing, color grading | Not implemented |

The remaining effects require additional render targets, depth inputs,
cubemap resources, and/or multi-pass frame-graph scheduling. They are not
represented by shader stubs or described as working features.

## Credits and shader-source inventory

Credits for the source project inspected while developing this renderer:
[Rustudio Android by GoyDevv](https://github.com/GoyDevv/Rustudio-Android)
and the [original Rustudio project](https://github.com/rustudio-org/rustudio).
No Rustudio shader source files are bundled in this repository.

The uploaded Rustudio-Android 1.1.0 archive contains ten WGSL source files,
including the viewport, clouds, environment-probe, post-processing, depth,
and vendored egui-wgpu shaders. Some of the renderer shader headers explicitly
describe Roblox Studio shader-pack ports. The exact paths, SHA-256 checksums,
feature descriptions, credits, and archive-license notes are documented in
[docs/RUSTUDIO_SHADER_INVENTORY.md](docs/RUSTUDIO_SHADER_INVENTORY.md).

The archive declares GPL-3.0-or-later for Rustudio-Android; its README says the
retained MIT notice does not make the Android fork dual-licensed. That license
does not establish permission to redistribute third-party Roblox-derived
shader source. We therefore credit and inventory the original files without
copying, renaming, comment-stripping, or republishing them here.

## Supplied Roblox archives

The supplied mobile client archive contains packed GLSL ES and Vulkan shader
libraries. The Vulkan pack contains engine-specific compiled program variants,
not a portable set of standalone material shaders. Their descriptor layouts,
constant buffers, textures, light-grid inputs, and render-graph dependencies
are not present in this app. The ARM64 archive contains libroblox.so and
support libraries, not a drop-in standalone renderer.

The Rustudio archive's own shader comments describe several WGSL files as
ports of Roblox Studio shader-pack programs. Its current Cargo metadata and
README identify the project as GPL-3.0-or-later; LICENSE-MIT is retained for
the original upstream baseline notice, not as a blanket MIT grant for the
Android fork. For that reason this project uses the archive only as a feature
inventory and does not copy its WGSL source.

The renderer does not bundle or load Roblox proprietary binaries or shader
modules. Its shaders are independently authored approximations.

## Android build

GitHub Actions compiles the GLSL files to SPIR-V and assembles the ARM64 debug
APK. Shader assets are generated during the workflow under
app/src/main/assets/vulkan/.

## Embedded Luau runtime

The Android native library now links the upstream Luau compiler and VM from
`luau-lang/luau`, pinned to commit `5d0e79e61d11ac01888802afabf2476d4e18a0f4` under its MIT license.
GitHub Actions checks out the submodule and compiles the VM for ARM64 Android.

Startup runs a small compile-and-execute smoke test so a broken VM link fails
visibly instead of being mistaken for a working script runtime. This is only
the language runtime foundation: the app does not yet expose Roblox's
`Instance`, `Workspace`, `Players`, `Humanoid`, or other engine APIs, and
it does not execute scripts embedded in RBXL places. Physics, character
controllers, UI services, and offline DataModel loading remain separate work.

## Known limits

- At most 512 instance records and 250,000 generated vertices per scene.
- Opaque primitive geometry only; no imported arbitrary triangle meshes yet.
- One directional shadow map, not a cascaded EVSM/local-light shadow system.
- No original Roblox light grid, environment probes, cubemaps, material maps,
  HDR post-processing, SSAO, bloom, or depth of field.
- No Roblox engine bootstrap and no use of libroblox.so.

Build and device verification must pass before treating an APK as ready.

## Automatic Baseplate startup

The source place is included at assets/places/Baseplate.rbxl.gz. Every GitHub Actions build runs tools/rbxl_to_instances.py against that exact binary Roblox place and regenerates app/src/main/assets/scene/instances.json before assembling the APK. The Android launcher Activity reads this scene immediately when its Vulkan surface is created; there is no place picker or Roblox startup screen. The full-screen view keeps only a small FPS/MSAA display, with drag-to-orbit and pinch-to-zoom camera controls.

The current supplied place contains one anchored, collidable Part named Baseplate. The importer reads its actual Size, CFrame, Shape, BrickColor, Material, Anchored, and CanCollide properties. Its renderer material roughness is a project-side approximation for Plastic.

This is a static offline scene renderer, not the full Roblox engine. It does not yet provide a player character, character controller, physics simulation, Roblox scripts, terrain voxel data, arbitrary MeshPart/Union meshes, or a full Roblox DataModel. The current Baseplate has no spawn location or character scripts. Opening straight into the Baseplate is implemented; full Roblox gameplay is not claimed.
