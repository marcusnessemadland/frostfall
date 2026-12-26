# Animation assets

Initialize the ozz-animation submodule and configure with CMake 3.24 or newer.
The default desktop plugin build includes the runtime, `skeletonc`, and
`animationc`. Only the compilers link ozz's offline builder library. The
plugin-owned glTF importer is adapted from ozz-animation 0.16.0's
`src/animation/offline/gltf/gltf2ozz.cc`. Its license notice is in the copy.

Both tools accept a Frost settings file. Source and skeleton paths are
relative to that file. Give each skeleton and clip its own persistent GUID.
Keep external buffers beside their glTF source with the original relative paths.

A skeleton recipe can contain:

```ini
guid=e69666cb-410c-46e8-8017-030db27fae52
source=../.source/character.glb
```

A clip recipe selects a glTF animation by name and references the cooked
skeleton used for its track order:

```ini
guid=89e3f48e-672c-4332-824e-575deee1fd6f
source=../.source/character.glb
skeleton=../../runtime/skeletons/character.bin
clip=Walk
```

From the project root, with the tools on PATH and output directories present:

```sh
skeletonc --config offline/skeletons/character.asset -o runtime/skeletons/character.bin
animationc --config offline/animations/walk.asset -o runtime/animations/walk.bin
```

Skeletons use a Frost SKEL v1 envelope. Clips use ANIM v1 with one typed
skeleton GUID dependency. The payload is a little-endian optimized ozz runtime
archive. Unnamed glTF nodes and clips use the importer's indexed names
(`node_0`, `animation_0`). Sampling of curves requiring resampling uses 30 Hz.

Register `frost::AnimationPlugin`. After startup, pass an owned `frost::Memory`
to `createSkeleton`, then pass the clip memory and resolved skeleton handle to
`createAnimation`. Both calls consume memory on success and failure. Handles
start with one reference. A live clip retains its skeleton. Use typed
`addRef`, `release`, and `getGuid` on the application thread. The asset pools
support 256 live skeletons and 1,024 live clips.

A graphics mesh with a skin exposes a borrowed `getMeshSkin` view, valid for
the lifetime of that mesh. Bind joints by name. For a sampled joint model
matrix J and the view's source-to-mesh matrix C, the column-vector deformation
matrix is C × J × inverseBind × inverse(C). This accounts for the mesh cooker's
axis and unit conversion. The compiler accepts four influences per vertex and
rejects additional influence sets. Draw-time deformation belongs to the
consumer of these assets.

Each independently animated entity owns an `Animator`. Create it with the
resolved skeleton, select a clip with `setAnimationTarget`, then call
`updateAnimator` once per simulation update. Repeating the current target
preserves playback time. A new target can fade from the displayed pose even
during an existing transition. `getAnimationPose` exposes borrowed model-space
joint matrices for attachments or skinning. Destroy the animator before plugin
shutdown. The public playback API is in [animation.h](include/animation/animation.h).
