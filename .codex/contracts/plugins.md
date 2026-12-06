# Plugin and dependency contract

Applies to engine plugins and game-provided implementations alike.

- Host applications choose plugins and descriptors. Declare real dependencies
  and registration order; do not assume the default editor/renderer is present.
- Core must not include game headers, WPF types, or backend-specific state.
  Engine code never depends on a consumer project.
- Runtime services must work without linking or starting the authoring editor.
  Reusing compiler tools does not require pulling the default editor into runtime.
- Registration describes services/systems; startup acquires their resources;
  shutdown releases them in dependency order. Preserve supported runner semantics.
- Treat display/native handles as borrowed from DevicePlugin. Do not destroy or
  replace the platform window behind its owner's back.
- Use explicit C-like native interfaces, error returns, and ownership. Managed
  bridge allocations and lifetimes must be defined on both sides.
- Do not solve a naming collision by linking two mutually exclusive implementations
  accidentally. Keep target names and host-selected implementations intentional.
- No circular compile/link/runtime dependencies and no hidden global singleton
  dependencies masquerading as plugin registration.

Inspect each plugin's `plugin.h`, descriptor, system registration, and target
definition. Verify startup, missing dependency, runtime-only, and close behavior
when changing composition.

Shared reusable systems are plugins. Keep registration and service ownership
explicit; a generic `preview` library is not a substitute for a world-generation
plugin. Separate gameplay-specific controllers from shared data/generation and
authoring inspection. Use one flat application namespace across plugin APIs and
implementations. Register only services the runtime actually uses. An engine
scene asset compiler may need the scene library without the application needing
`frost::ScenePlugin` at runtime.
