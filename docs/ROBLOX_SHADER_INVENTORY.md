# Supplied mobile shader-pack inventory

Source: com.roblox.client.zip supplied in this conversation.

The archive contains two packed shader libraries:

- assets/shaders/shaders_glsles3.pack
- assets/shaders/shaders_vulkan_mobile.pack

The Vulkan mobile pack contains compiled SPIR-V program variants and engine
utility passes. Its program groups cover rendering and post-processing areas
such as clustered/instanced geometry, light-grid processing, depth handling,
shadow filtering, blur, and final compositing. These are engine pipeline
components, not portable surface shaders.

The current project keeps its own GLSL source under app/src/main/shaders/
and compiles it to SPIR-V in GitHub Actions. It does not extract, bundle, or
load the proprietary packed modules.
