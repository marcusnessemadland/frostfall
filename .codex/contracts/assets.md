# Asset and compiler contract

Shared foundation for engine assets and game-specific asset types. Inspect
`include/frost/asset.h`, the owning loader, and compiler before changing a format.

- Editable source and `.asset` metadata are distinct from cooked runtime data.
  Editors author source; compiler tools validate and produce runtime assets.
  Runtime execution reads cooked assets and does not require source or editor.
- A source asset's GUID is persistent identity. Renaming a file does not generate
  a new GUID. Duplicating an asset does. Persistent references use GUID plus type;
  runtime resource handles are resolved separately.
- Validate the common envelope, sizes, offsets, counts, overflow, dependencies,
  payload version, and referenced types before reading/uploading data.
- Use explicit little-endian encoding helpers and the supported common envelope.
  Do not dump native structs, pointers, padding, or `std` object layouts to disk.
- Missing, malformed, mistyped, and cyclic dependencies produce useful errors.
  Do not silently substitute a success result, recurse without bounds, or allow
  dependencies to resolve against unrelated stale files.
- Ownership of the input memory, resolved handles, references, and partial-created
  resources must be explicit on success and every failure path.
- Keep format writers, readers, versions, and tests coordinated. Document actual
  backward compatibility rather than assuming it.
- Publish completed output safely; a failed compiler should not destroy the last
  valid result. Incremental signatures cover relevant source, dependencies,
  settings, and tool version/binary changes.
- Capture compiler diagnostics, exit codes, and failure context in authoring tools.
  Launch tools with correctly quoted argument/path boundaries; no shell-built
  destructive operations or unnecessary visible helper windows.
- Coordinate conventions are part of the asset interface: units, up/forward axes,
  handedness, winding, UVs, pivots, bounds, and semantic/hull rotations. Authored
  interfaces, collision and height samples must use the converted mesh space,
  including import reflections. Evaluate generated surface samples on the actual
  triangulation; bilinear interpolation can disagree with non-planar quads.

Common envelope version and type-specific payload versions are different things.
Inspect their declarations; do not freeze numeric values in guidance that can
become stale. Raw backend shader outputs are not automatically common envelopes.

## ASSET-OFFLINE-001 -- Standard geometry interchange

User direction, 2026-12-08: glTF and GLB are the officially supported offline interchange formats for geometry, skeletons and animation clips.
Geometry import/compiler workflows must support .gltf and its companion buffers
and images; GLB is also appropriate. Preserve node transforms, units, normals,
UVs and persistent asset identity. Validate/copy complete local packages and
track companion-file changes. State unsupported glTF features explicitly.
Legacy readers may remain for existing content; runtime consumes validated
compiled assets rather than depending on glTF source or authoring tools.
## ASSET-LAYOUT-001 -- Source, metadata and runtime trees

User direction, 2026-12-09: source art and companions belong under
`offline/.source/`; editable `.asset` documents belong in visible category
folders under `offline/`. Imports preserve complete source packages and create
persistent metadata, rather than putting raw art beside runtime executables.
The asset browser shows the offline tree, supports creating folders, and marks
assets needing compilation when their runtime output is missing or stale.
Explicit editor compilation writes `runtime/<same-relative-path>.bin` for
`offline/<same-relative-path>.asset`, preserving folder structure. Saving and
previewing do not publish runtime assets. Keep temporary authoring snapshots
under hidden offline/runtime subdirectories and clean them after use.

## Animation and mesh skinning

Animation owns skeleton hierarchy, rest poses and clips. Graphics owns mesh
joint indices, weights, named palette entries and inverse bind matrices. Neither
plugin links the other. Clients resolve a mesh palette against skeleton joint
names. Mesh palette order and animation track order may differ.

See [the animation plugin](../../plugins/animation/README.md) for cooking and
lifetime rules. Mesh v6 adds a skin palette after the material slots. Each entry
has a length-prefixed UTF-8 name and a column-major inverse bind matrix. A
column-major source-to-mesh matrix precedes the entries. Vertex layouts carry
four unsigned 16-bit indices and four float weights. Rigid primitives in a
mixed mesh have zero weights. Static meshes continue to cook as v5 and both
runtime readers accept v4, v5 and v6.
