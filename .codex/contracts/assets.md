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
  handedness, winding, UVs, pivots, bounds, and semantic/hull rotations.

Common envelope version and type-specific payload versions are different things.
Inspect their declarations; do not freeze numeric values in guidance that can
become stale. Raw backend shader outputs are not automatically common envelopes.
