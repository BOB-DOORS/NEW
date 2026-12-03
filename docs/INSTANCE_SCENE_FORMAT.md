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
