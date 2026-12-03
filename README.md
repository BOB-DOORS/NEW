# Vulkan Renderer Host

A Vulkan-only Android ARM64 rendering experiment. The app creates an Android
SurfaceView, obtains an ANativeWindow, creates a Vulkan Android surface,
selects a physical device and graphics-present queue, creates a swapchain, and
renders a rotating 3D cube using SPIR-V shaders. It does not create an EGL
context or call OpenGL ES.

## Build

GitHub Actions installs the Android NDK and CMake, compiles GLSL shaders to
SPIR-V using glslc, then builds an ARM64 debug APK.

The renderer requests Vulkan 1.0 plus VK_KHR_android_surface, VK_KHR_surface,
and VK_KHR_swapchain. A device without the required Vulkan surface or swapchain
support will display a startup error.

## Rendering/material reference

The fragment shader is an independent metallic-roughness PBR approximation.
It uses Roblox's published material-reference baseline for Matte Plastic:
roughness 0.40 and metalness 0.00. The directional-light and ambient values,
tone mapping, shader code, and pipeline are our own approximation; they are
not Roblox's proprietary shader constants or source.

Official Roblox material references:
https://create.roblox.com/docs/art/modeling/material-reference

## Important limitations

This is not the official Roblox renderer. The supplied libroblox.so analysis
shows direct EGL/OpenGL ES dependencies, and the Android startup analysis
describes the original app bridge and native lifecycle. This independent
Vulkan app does not initialize libroblox.so.

The supplied HonchoPraying.rbxm references external mesh and texture asset IDs;
this first Vulkan milestone does not yet parse RBXM or fetch and decode those
mesh assets. It is a GPU/pipeline validation renderer, not a full Roblox
scene or avatar renderer.

No proprietary Roblox binaries, decompiled code, or private assets are included.
