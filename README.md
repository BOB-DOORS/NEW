# Vulkan Roblox-style PBR renderer

An independent Vulkan-only Android ARM64 scene renderer. The current demo draws
a gray plastic-style cube over a baseplate with directional lighting, a filtered
shadow map, an analytic sky, hardware MSAA when supported, and a live
FPS / active-refresh overlay.

## Rendering update

The fragment shader now uses an energy-conserving Cook-Torrance lighting model
with GGX normal distribution, Smith-Schlick geometry, Schlick Fresnel, and
the recovered Roblox roughness / BRDF-fit constants. Diffuse and specular
responses are separated, and the environment approximation is roughness-aware.

The sky shader now uses an analytic Rayleigh + Mie atmosphere approximation,
a sun disc, and a forward-scattering halo. It requires no cubemap, lookup
texture, or additional descriptor, keeping the path light enough for mobile.

The shadow pass retains the recovered Roblox depth / strength attenuation form
and weighted 3x3 PCF. Receiver bias is slope-aware. This is still one directional
shadow map, not Rustudio's four-cascade EVSM system.

## Roblox mobile shader-pack work

The supplied mobile APK includes GLSL ES and Vulkan shader packs. The extracted
PBR fragment shader uses a two-channel shadow texture and the following
visibility equation:

`(1 - step(storedDepth, receiverDepth) * clamp(CB0[29].z + CB0[29].w * abs(receiverDepth - 0.5), 0, 1) * storedStrength) * skylightVisibility`

The standalone shader uses the recovered roughness and BRDF-fit coefficients,
gamma-2 material linearisation, and sqrt/exposure output conversion. The
runtime constant buffers, diffuse/specular maps, light grid, skylight grid, and
prefiltered environment cube are not part of this minimal sample scene.

## Android performance

- 1536 x 1536 directional shadow target, depth/strength output, slope bias,
  and weighted 3x3 PCF.
- Hardware 2x MSAA when available; 4x is accepted if 2x is unavailable;
  otherwise a valid 1x render pass is used.
- Surface-format selection checks Vulkan image-format sample masks and the
  device color/depth sample limits.
- FIFO presentation follows Android display refresh. There is no hard-coded
  60 FPS limiter; the overlay reports FPS, sample count, and active Hz.
- The shaders use fixed-cost loops and no extra texture bindings.
- The frame loop no longer calls `vkQueueWaitIdle` after every frame; it relies on the frame fence and ordered graphics/present queue operations to avoid a CPU-side present stall.
- Vertex normals use an inverse-transpose normal matrix for correct lighting under non-uniform scale.

## Scope and known gaps

This is not the official Roblox renderer and does not load or call
`libroblox.so`. It remains a single-scene Vulkan prototype. It does not yet
implement Rustudio's cascaded EVSM sun shadows, local-light shadow atlas,
3D light grid, environment probes, real Roblox material textures, HDR scene
target, SSAO, bloom, or depth of field. Those systems need the corresponding
scene resources and render passes, not just additional fragment-shader code.
