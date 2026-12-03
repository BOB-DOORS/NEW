# Renderer scope and evidence

## What this milestone implements

- Native Android Vulkan surface creation from an ANativeWindow.
- Vulkan physical-device selection and graphics/presentation queue selection.
- VK_KHR_swapchain creation, image views, render pass, depth image and framebuffers.
- A graphics pipeline compiled from GLSL to SPIR-V in CI.
- A rotating 36-vertex cube, depth testing, and frame synchronization.
- Resize and Activity surface lifecycle handling.

The renderer source calls Vulkan directly. It does not create an EGL context or issue OpenGL ES commands.

## What is exact vs. inferred

The supplied reverse-engineering notes show the original Android bridge and the native library's direct EGL/OpenGL ES imports. They expose the Java declaration of getActiveShaders(), but not the returned shader identifiers, shader source, uniforms, material tables, light constants, tone mapping or post-processing values. Therefore those notes cannot establish the original shader constants.

The public Roblox material-reference page provides a Matte Plastic baseline of roughness 0.40 and metalness 0.00. Those two material values are used in the independent demo shader. The key-light direction/intensity, ambient term, microfacet implementation, and display mapping are authored approximations, not copied engine constants.

## Not implemented yet

- RBXM parser and scene graph import.
- Resolving MeshPart MeshId, TextureID, decals and PBR maps.
- Roblox material system and its base-material shader variants.
- Terrain, skinned meshes, animation and particle systems.
- Shadow maps, cascaded shadows, environment probes, post effects and Roblox UI.
- Roblox native engine bootstrap or libroblox.so integration.

The uploaded HonchoPraying.rbxm references remote rbxassetid assets. This APK is a Vulkan pipeline/GPU test and should not be described as rendering that avatar or reproducing the complete Roblox renderer.

## References

- Roblox Material references: https://create.roblox.com/docs/art/modeling/material-reference
- Roblox GraphicsMode enum: https://create.roblox.com/docs/reference/engine/enums/GraphicsMode
- Vulkan Android surface extension: https://docs.vulkan.org/refpages/latest/refpages/source/vkCreateAndroidSurfaceKHR.html
