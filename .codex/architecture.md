# Engine architecture and source map

The shared conventions and contracts apply to this engine and game-side
implementations. This map describes implementation responsibilities, not a
template for recreating every engine subsystem in a game.

## Dependency direction

Core services are independent of game code and rendering backends. Plugins
depend on core services and declared plugin interfaces. Host applications select
plugins and own game policy. Authoring applications depend on runtime interfaces
and compiler tools; runtime execution must not require the authoring editor.
Tool reuse does not require building the default graphics/editor plugins.

| Location | Responsibility |
|---|---|
| `include/frost/`, `include/frost/inline/`, `src/` | Core API and implementations: allocation, math, errors, I/O, handles, ECS, reflection, assets, platform services |
| `plugins/device/` | SDL platform window, input, display/native handles |
| `plugins/graphics/` | Default bgfx renderer and graphics asset services |
| `plugins/graphics/tools/` | Mesh, texture, material, and shader compilers |
| `plugins/physics/` | Independent Jolt fixed-step simulation, character and rigid-body components, collision shapes and glTF compiler |
| `plugins/animation/` | Cooked skeletons and animation clips, ozz runtime and glTF compilers |
| `plugins/scene/` | Scene assets, typed dependencies, reflected component instantiation and entity lifetime |
| `plugins/editor/` | Native authoring session, WPF host/bridge, documents, preview; scene/import tools |
| `plugins/imgui/` | Optional immediate-mode UI integration |
| `examples/helloworld/` | Engine integration example, not engine/game policy |
| `scripts/`, root CMake | Target composition and platform/build configuration |
| `3rdparty/`, plugin `3rdparty/` | External code and submodules; preserve upstream interfaces/licenses |

## Core principles

- Explicit allocators, `frost::Error`, `Memory`/reader/writer APIs, typed handles,
  and explicit references are established facilities. Read them before writing
  replacements in engine or game tools.
- A `World` owns entities, component/resource storage, and schedules. Systems
  declare their data access. Reflection describes authored values and bindings;
  it is not C++ RTTI or a substitute for an explicit lifetime model.
- Startup/frame/shutdown schedules establish service lifetime. Release scene
  instances and references before graphics services; release platform services
  after dependent services stop.
- Native plugin interfaces should not expose WPF types, private renderer state,
  game-specific data, or new allocating STL ownership as an integration contract.
- Persist asset GUIDs and validated typed dependencies; resolve runtime handles
  after loading. Do not serialize pointers, native struct padding, or live ECS
  entity handles as cross-session identity.

## Source references before editing

Read the owning public header and implementation, the relevant contract, and a
real caller. Important entry points include `ecs.h`, `reflection.h`, `asset.h`,
`allocator.h`, `error.h`, `readerwriter.h`, `handle.h`, and each plugin's `plugin.h`.
Use the pinned bgfx headers for the actual API version; online examples can target
another swap-chain or shader-tool version.

The build currently uses C++20 and static core linkage. That does not approve
unrestricted modern-C++ usage. There are existing style violations in native
tools/editor and some core declarations; see the convention baseline. Do not
copy them into new work or silently rewrite them during unrelated tasks.
