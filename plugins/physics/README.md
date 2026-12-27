# Physics

Register `frost::PhysicsPlugin` and create bodies after Startup. Each ECS
world owns a Jolt simulation that advances in FixedUpdate using
`TimeResource::fixedDelta`. Distances are metres, up is +Y, velocities are
metres per second, and a positive rigid-body mass is in kilograms.

Use `CharacterComponent::create` with a foot position and capsule description.
Write horizontal intent to `desiredVelocity` before the fixed step. Read
`position`, `velocity`, and `grounded` afterward. The character controller
uses gravity, stair stepping, slope limits and contact impulses on dynamic
bodies. Each character interacts with rigid bodies. Character-to-character
collision is outside the current implementation.

Use `RigidBodyComponent::create` to attach a collision shape. A zero mass
creates a static body. Dynamic bodies require a convex shape. The simulation
retains each body's native shape, so callers may release their collision
handle after attachment. Removing the component or despawning its entity
removes its actor. Recreating an actor on the same entity replaces it.

## Collision assets

Initialize the plugin's Jolt and cgltf submodules. Build `collisionc` and
pass a recipe with `--config input.asset -o output.bin`. Paths are relative
to the recipe. Example:

```ini
guid=fb09bee2-b4ac-4956-baa7-e8c2a57eb488
source=../.source/prop.gltf
shape=convex
```

The compiler accepts static triangle primitives in glTF and GLB, applies
scene node transforms and reflected winding, and drops degenerate triangles.
Use `shape=mesh` for concave static geometry or `shape=convex` for one hull
around the selected scene. Supply a rigid proxy for skinned, morph-target,
compressed or sparse-index geometry.

COLL v1 uses a Frost asset envelope followed by little-endian shape kind
(0 for triangles, 1 for hull), point count, and float XYZ triplets. Convex
assets contain the hull vertices. Triangle assets contain face triplets.
Jolt builds its native shape and acceleration data on creation. Pass owned
`Memory` to `createCollision`, or supply transient procedural triangles to
`createTriangleCollision`. Runtime playback has no dependency on cgltf,
graphics, or animation.
