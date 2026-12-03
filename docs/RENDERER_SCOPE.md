# Shader-value extraction and renderer scope

## Source examined

- The official Android application archive provided in the conversation.
- `assets/shaders/shaders_glsles3.pack`, containing GLSL ES 3.00 shader text.
- `assets/shaders/shaders_vulkan_mobile.pack`, containing mobile Vulkan shader modules.
- `lib/arm64-v8a/libroblox.so`, used to verify engine identifiers and native dependencies.

## Numeric values recovered from the GLSL ES shader pack

The PBR fragment source has the following compiled shader coefficients:

| Name | Value |
| --- | --- |
| Specular roughness bias | 0.089000001549720764 |
| Specular-map green scale | 0.91100001335144043 |
| Environment reflection LOD multiplier | 1.5882352590560913 |
| LightMapTexture multiplier | 120.0 |
| BRDF fit A | (-1.0, -0.0275, -0.572, 0.022) |
| BRDF fit B | (1.0, 0.0425, 1.04, -0.04) |
| BRDF exponent factor | -9.279999732971191 |
| BRDF output scale | (-1.03999996185, 1.03999996185) |
| Dielectric F0 | 0.03999999910593033 |

The shader's roughness mapping is:
`0.089000001549720764 + (SpecularMapTexture.g * 0.91100001335144043)`.

The GLSL declares `plasticRoughness` as a member of `PartMaterialConsts`.
That member is supplied at runtime; the shader pack does not provide its
default value as a numeric literal. The cube shader therefore does not claim
to recover Roblox's default plastic roughness.

## Gray-cube implementation

The Vulkan test mesh has six normals and one uniform gray albedo. It uses
the recovered roughness mapping and BRDF-fit coefficients in independently
authored Vulkan GLSL. The sample's synthetic specular-map green value is 0.5
because there is no specular map in this one-cube scene. This value is a test
input, not an official Roblox material default.

The Environment LOD multiplier is used for an analytic environment-light
approximation because no Roblox cubemap is loaded. The 120.0 LightMapTexture
multiplier is documented but is not sampled because this test has no light-grid
texture. Key light, ambient radiance, analytic environment colors, and final
display transform are approximations authored for the test.

A centered 16:9 viewport is used within the phone surface so the gray cube
retains natural proportions on an ultra-wide landscape display.

## Not implemented

- Exact runtime material constant-buffer values.
- Roblox environment cubemap and LightMapTexture.
- Roblox's complete lighting/shadow pipeline and post-processing.
- Scene/model import, meshes, textures, animation or particles.
- Original engine bootstrap or libroblox.so initialization.

This milestone is a Vulkan-only renderer validation and selected numeric shader
coefficient adaptation. It is not a drop-in reimplementation of Roblox's
complete graphics engine.
