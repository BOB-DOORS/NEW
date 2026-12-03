# Renderer scope and source boundaries

## Supplied source archives

The supplied client archive contains packed GLSL ES and Vulkan shader
libraries. The Vulkan pack contains precompiled engine programs and variants;
the programs depend on Roblox-specific descriptor layouts, constant buffers,
textures, light-grid resources, and render-graph scheduling.

The separate ARM64 archive contains libroblox.so and supporting native
libraries. Those binaries are part of the Roblox application, not a
standalone graphics API. The current project does not bundle or invoke them.

## Independent implementation

The project uses its own GLSL source and Vulkan render passes. The material
shader is a standard Cook-Torrance implementation with GGX distribution,
Smith geometry, Schlick Fresnel, roughness, and metallic parameters supplied
per instance. The sky is analytic. Shadows use one depth/strength target and
a weighted 3×3 PCF filter.

These are independent approximations of familiar real-time rendering
techniques. They are not copied Roblox shader modules and do not reproduce
the full Roblox engine pipeline.

## Scene input

The app loads app/src/main/assets/scene/instances.json. Android parses the
JSON and passes 15 floats per instance through JNI. Native code generates
Block, Sphere, and Cylinder geometry, applies world transforms and
inverse-scale normal transforms, calculates scene bounds, and combines the
result into a single vertex buffer shared by the color and shadow passes.

Current limits are 512 instance records and 250,000 generated vertices.
Arbitrary MeshPart/Union geometry, texture maps, hierarchy, terrain, and
Roblox DataModel behavior are not imported.
