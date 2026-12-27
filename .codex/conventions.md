# Shared engineering conventions

Status: active. Applies to Frostfall and all projects using it, including Ritual.
User-confirmed style: Orthodox, C-like C++, following Frostfall core and bgfx/bx.
Current Ritual implementation is not an approved coding-style reference.
Existing conflicting engine/tool code is also not an exemption.

## Authority and scope

- Current user instructions override repository guidance. Keep task-specific
  exceptions scoped to that task; change lasting rules only when explicitly
  directed. Higher-priority platform instructions remain applicable.
- These C++ rules apply to first-party runtime, plugins, native editor code,
  tools, examples, and temporary verification code in both engine and game. Tools are not a blanket
  exception for STL, streams, or exceptions.
- Use idiomatic C# for managed WPF code and the host language's conventions for
  scripts. Shared dependency, authoring, validation, and maintenance rules still
  apply. Do not translate C++ enum wrappers into C#.
- Preserve third-party licenses and APIs. Do not reformat or change vendored code
  to make it resemble first-party code. Edit generators rather than outputs.
- Compatibility and valid serialized data are obligations, not reasons to hide
  a required format/API migration. Plan coordinated changes when needed.

## CXX-001 -- Named enum types

Use a wrapper struct containing `enum Enum`, not `enum class` or `enum struct`.
The type is `EnumName::Enum`; values are `EnumName::Value`.

```cpp
struct RendererType
{
	enum Enum
	{
		Direct3D11,
		Vulkan,

		Count
	};
};

RendererType::Enum renderer = RendererType::Vulkan;
```

Use an explicit underlying integer type when a binary format or ABI requires it.
Add `Count` only when meaningful; do not serialize it as a valid value. Anonymous
integer flag constants inside a wrapper, as in Frostfall graphics flags, remain
appropriate when there is no named enum type. Document flag widths and bits.

## CXX-002 through CXX-006 -- Language subset

- **CXX-002:** No new C++ stream-based I/O or formatting. Use Frostfall readers,
  writers, formatting, and file APIs; use C functions where appropriate.
- **CXX-003:** No new C++ `throw`, `try`, or `catch`. Report expected failures
  through return values and `frost::Error`, with context. Do not enable exception
  handling merely to accommodate new application code. A required external ABI
  declaration such as placement `new`'s `throw()` is not a throw expression.
- **CXX-004:** No RTTI (`dynamic_cast`, `typeid`) or enabling RTTI for a new
  dependency. Use existing explicit IDs, handles, and reflection facilities.
- **CXX-005:** No new allocating STL containers, owning strings, smart-pointer
  ownership graphs, `std::function`, `std::async`, or `std::filesystem` code.
  Use Frostfall facilities, explicit storage and allocators, and established
  bx/tinystl integrations where already appropriate. Never assume a container
  respects the engine allocator: inspect its allocator adapter and lifetime.
- **CXX-006:** For C runtime headers use `<stdint.h>`, `<stdio.h>`, `<string.h>`,
  `<math.h>`, etc., rather than C++ wrappers such as `<cstdint>` or `<cstdio>`.
  Prefer an existing Frostfall abstraction over introducing raw platform calls.

C++20 is the configured compiler standard, not an invitation to use every
feature. Existing ECS templates, traits, reflection, lambdas, and `constexpr`
may be used where they solve a concrete problem. Do not replace working ECS
APIs with C-like imitation APIs or add generic frameworks for speculative reuse.
Keep templates and abstractions proportionate to the implementation need.
Do not introduce C++ modules, template puzzles, or hidden global registration.

## CXX-007 -- Formatting and names

`.editorconfig` is authoritative: UTF-8, LF, tabs of width four, final newline,
100-column code and 80-column Markdown guidance. Do not import an unrelated
formatter preset or copy the generated Ritual formatting.

- Use Allman braces and indent namespace contents, following Frostfall core.
- Types use `PascalCase`; functions and ordinary data fields use `camelCase`.
- Function parameters use `_camelCase`; private owned object members use `m_`;
  file/static implementation state uses `s_`; named constants use `kName`.
  Plain public records/components keep ordinary descriptive field names.
- Put pointer/reference markers with the type: `const char*`, `World&`.
- Follow Frostfall's `NULL` pointer spelling and explicit pointer/handle checks.
- Prefer fixed-width integer types for counts, IDs, flags, and serialized data.
  Use `size_t` where the interfacing API requires it; check narrowing explicitly.
- Use descriptive explicit types. `auto` is useful where the type is clear or
  an existing generic ECS API makes spelling it impractical, not everywhere.
- Follow Frostfall's multiline declaration style with leading continuation
  commas when wrapping parameter/initializer lists. Avoid compressed statements.
- Headers use the established project header guards, namespaces, and `inline/`
  arrangement where appropriate. Keep a header self-contained.
- Preserve existing copyright and attribution. Use the repository's own notice
  for new first-party code; do not replace upstream authorship.

Look at `include/frost/allocator.h`, `error.h`, `handle.h`, `ecs.h`, and the pinned
bgfx/bx headers for concrete style. Those references do not override these rules
when a legacy declaration conflicts with them.

## CXX-008 -- One application namespace level

Use only the flat application namespace: `frost` in the engine or `ritual` in
the game and its plugins. Do not add nested namespaces such as
`ritual::terrain`, `ritual::authoring`, or `frost::detail`. Do not nest anonymous
namespaces inside them. Use descriptive type/function names and file-local
`static` helpers rather than creating namespace hierarchies. Namespace aliases
to existing external APIs are not new scopes; do not use aliases to disguise a
new application hierarchy. This rule concerns C++, not managed C# namespaces.

## OWN-001 -- Explicit ownership and allocation

Make the owner, allocator, lifetime, and release operation clear. Use engine
allocation facilities and allocator parameters at ownership boundaries. Avoid
new/delete, shared ownership, and hidden heap allocation in runtime hot paths.
Do not add a second lifetime system around an existing typed handle or ECS owner.
Pair partial initialization with explicit cleanup on every failure path. Check
sizes, overflow, invalid handles, truncation, and untrusted asset ranges.

Small local constructors/destructors and existing engine scope helpers are
useful; do not turn simple storage into a hierarchy of ownership wrappers.
Respect established move/destruction hooks and borrowed-pointer lifetimes.

## API-001 -- Small, explicit APIs

Keep development-time validation and error handling to the minimum needed for
correct behavior. Prefer straight-line code that is easy to step through in the IDE.

Prefer records, functions, handles, and existing interfaces to deep inheritance.
Document ownership, units, coordinate systems, thread affinity, and failures.
Keep game policy out of engine interfaces. Reuse an existing engine facility
before writing another path, process, asset, container, or renderer abstraction.
Read declarations and actual call sites before relying on an API's behavior.

## BUILD-001 -- Generated work

Use `add_custom_command` for generated files, asset and shader compilation,
managed builds, and deployment. Do not introduce `add_custom_target` in
first-party engine or project build definitions. Attach real outputs/stamps to
ordinary targets with complete input/tool dependencies. Handle configurations
and asset-only changes; an unchanged build must skip generated work.
Do not edit third-party CMake merely to remove its upstream convenience targets.

## ARCH-001 -- Shared architecture

The engine is game-independent. Runtime code must not depend on the authoring
editor. Editors author assets and invoke compiler tools; they are not scripting,
packaging, or game-maker frameworks. No circular module or asset dependencies.
Shared reusable systems belong in plugins, with explicit descriptors/resources
and `PluginI` registration. Do not create catch-all integration libraries named
`preview` or put player/game policy into a shared plugin. Name a plugin for its
actual responsibility. Check whether an existing engine plugin is used before
registering it; do not keep unused runtime plugins "just in case". Compiler-only
library dependencies do not imply runtime plugin registration.

Apply the detailed ECS, plugin, asset, graphics, and editor contracts to both
engine implementations and game implementations of these systems.

## WORK-001 -- Changes and verification

Keep the change focused. Preserve unrelated local work and third-party changes.
Do not treat this guidance setup as authorization for bulk source cleanup.
Fix behavior and update affected contracts together. Run relevant checks and
report what actually ran, passed, failed, or was not available. Do not invent
test targets, silently regenerate a baseline, or claim compilation proves UI,
GPU behavior, performance, or physical gamepad input.

Use [maintenance.md](maintenance.md) to persist chat corrections. Never use
Ritual's existing style to weaken these shared requirements.

## WORK-002 -- Temporary tests only

Do not retain first-party tests, fixtures, self-test modes, test targets/options,
or CTest registrations in either engine or game. Any tests Codex needs must be
created inside the active build directory and remain unsubmitted artifacts,
removed when that build directory is deleted. This includes tests for guidance
checkers. Do not promote temporary tests into source during later maintenance.
Preserve upstream tests inside vendored dependencies; keep them disabled in the
application build. Production depth/alpha/hit-testing and asset/runtime validation
are application behavior, not test suites to remove.

Static convention tools remain engineering tools. Their temporary verification
fixtures also belong under build. Follow the same rule for runtime harnesses,
test assets, test scripts, and generated reports.
