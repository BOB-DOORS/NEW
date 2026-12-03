# Roblox mobile shader-pack inventory

Source: the two ZIP archives supplied in this conversation. This page lists
pack-table program/group identifiers only; it does not reproduce shader
source or binary data.

The GLSL ES pack scan found 25 top-level entries and 1,144 embedded
`#version` markers. The Vulkan mobile pack scan found 26 top-level entries
and 1,766 SPIR-V module signatures. Some programs have multiple variants and
these counts are not a one-to-one shader-to-program mapping.

## GLSL ES pack entries

- `default`
- `ProfilerFS`
- `ProfilerVS`
- `FXCompositingLinearFS`
- `FXCompositingFS`
- `LightGridPointSplatVS`
- `SelectionOutlineTeamCreateFS`
- `SelectionOutlineHoverFS`
- `SelectionOutlineFS`
- `Blur7FS`
- `Blur5FS`
- `Blur3FS`
- `Blur1FS`
- `ShadowEvsmVBlurLFS_9`
- `AdornOnTopFS`
- `CheckerboardDepthFS`
- `AdvStarsVS`
- `ShadowEvsmPassThroughVS`
- `ShadowEvsmCopyFS`
- `ShadowEvsmRemapFS`
- `ShadowEvsmClearFS`
- `DownSampleGjoelMipFS`
- `SmoothClusterVTFSUnifiedCompressed`
- `DownSampleGjoelLinearFS`
- `HighlightStudioSelectionTeamCreateFS_`

## Vulkan mobile pack entries

- `<default>`
- `VoxelBufferCopyCS`
- `CompressAstc6x6RgUncorrelatedCS`
- `CompressAstc6x6RgbCS`
- `CompressAstc4x4RgbCS`
- `Memcpy48CS`
- `ScatterMemcpy48CS`
- `motionBufferFastClusterVS`
- `motionBufferInstancedClusterVS`
- `motionBufferDepthASWHack`
- `motionBufferInstancedClusterPS`
- `InstancedUploadCFrame`
- `LightGridCullCountOffsetCS`
- `LightGridCullGatherCS`
- `LightGridCullCS`
- `ProfilerFS`
- `ProfilerVS`
- `ClearFourChannelCS`
- `ClearTwoChannelCS`
- `LinearizeDepthAAFS`
- `FXCompositingLinearFS`
- `FXCompositingFS`
- `LightGridPointSplatVS`
- `SelectionOutlineTeamCreateFS`
- `SelectionOutlineFS`
- `Blur7FS`

## Relevant material and shadow path

The extracted PBR path reads a two-channel `ShadowMapTexture`, compares its
stored depth with projected receiver depth, then weights attenuation with the
sample strength and runtime constant-buffer terms. The exact runtime shadow
control values are not encoded as fixed defaults in the pack.

The Vulkan renderer ports the extracted depth/strength attenuation equation,
albedo-squared lighting structure, exposure curve, roughness mapping, and
BRDF-fit coefficients. The shadow map uses a depth attachment, slope bias, and
weighted 3×3 PCF. It uses test values in place of the original `CB0[29].z/w`
runtime terms and the actual skylight/light-grid inputs. It does not reproduce
the named EVSM blur/copy/remap/clear render graph or Roblox's complete shadow
pipeline.

The PBR shader also uses extracted specular roughness mapping and BRDF-fit
coefficients. Original environment cubemaps, specular/normal maps, light-grid
textures and material constant buffers are not part of the one-cube scene.
