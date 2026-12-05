# Automatic import of the bundled Baseplate

The exact user-supplied Baseplate binary is stored, losslessly gzip-compressed, at assets/places/Baseplate.rbxl.gz. The GitHub Actions workflow runs tools/rbxl_to_instances.py before packaging and writes the result to app/src/main/assets/scene/instances.json.

The importer reads the version-0 RBXL file header and chunks, decompresses LZ4 chunks, resolves class IDs and referents, checks the PRNT parent relationship, then reads the Part Name, Anchored, CanCollide, CFrame, Size, Shape, BrickColor, Material, and Transparency properties. Roblox's transformed float encoding and byte-interleaved property arrays are decoded. It requires one anchored, collidable Part directly beneath Workspace and rejects unsupported input rather than inventing a substitute shape.

For the supplied file it imports one Block: 512 × 20 × 512, centered at (0, -10, 0), BrickColor 199 (Dark stone grey), Material Plastic. Color is converted from the BrickColor RGB palette. The material-to-roughness value is an independent renderer approximation.

The app's launcher Activity loads the generated JSON automatically when its Vulkan surface is created. It does not start Roblox or contact Roblox services.

This importer is intentionally narrow and specific to the supplied static place. It does not yet import arbitrary DataModel hierarchies, MeshParts, unions, terrain, textures, scripts, SpawnLocations, or player state. The current place contains no spawn object or character controller.
