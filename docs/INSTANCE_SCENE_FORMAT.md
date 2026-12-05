# Instance scene input

The renderer no longer requires a Roblox place/model file as its scene input.
It reads app/src/main/assets/scene/instances.json and converts renderable
instance records into a shared Vulkan vertex buffer.

## Format

The root object uses format = "instance-scene", version = 1, and an
instances array. Every record describes one renderable Part-like instance:

| Property | Type | Meaning |
|---|---|---|
| name | string | Optional label; not used by the renderer |
| className | string | Optional source label; currently informational |
| shape | string | Block, Sphere, or Cylinder |
| position | vec3 | World position |
| size | vec3 | Full dimensions; all components must be positive |
| rotation | vec3 | Euler angles in degrees, X/Y/Z |
| color | vec3 | RGB values from 0 to 1 |
| roughness | number | 0.045 to 1 |
| metallic | number | 0 to 1 |

The Android loader packs each instance into 15 floats and passes the data
through JNI. Native code builds primitive geometry, applies each instance
transform and inverse-scale normal transform, combines the geometry, then
uploads one Vulkan vertex buffer. The same world-space geometry is used by
the surface and shadow passes.

The first implementation supports at most 512 instances and 250,000 generated
vertices per scene. It supports opaque primitive geometry only. Hierarchy,
scripts, physics, decals, texture maps, arbitrary MeshPart/Union meshes,
terrain, and Roblox property semantics are not loaded. Export those assets
to this small schema or extend the importer before expecting them to render.

This is an independent scene format, not an .rbxl/.rbxlx or .rbxm/.rbxmx
parser. It lets the renderer receive renderable instance data without
booting Roblox Studio or libroblox.so.


## Generated from the supplied Baseplate

The repository source place is assets/places/Baseplate.rbxl.gz. The Android build runs tools/rbxl_to_instances.py on it and overwrites app/src/main/assets/scene/instances.json before compiling the APK. The imported Part properties are read from the binary RBXL chunks rather than guessed from a generic cube. The importer currently validates and imports the single anchored Baseplate Part and rejects unsupported geometry/material/color/CFrame cases instead of silently substituting a placeholder.

The place has a 512 × 20 × 512 Block centered at (0, -10, 0), with BrickColor 199 (Dark stone grey), Plastic material, Anchored=true, and CanCollide=true. The renderer uses the actual geometry, color, shape and transform values. Roughness 0.78 is the renderer's approximation for the Plastic material, not an exact Roblox shader parameter.

The launcher Activity loads the generated scene automatically at startup. No Roblox client, account, network session, or Roblox start UI is involved. The project remains a static scene viewer: no avatar spawning, character movement, runtime physics, scripts, or Roblox service emulation.
