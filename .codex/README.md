# Frostfall agent guide

This is the authoritative engineering guidance for Frostfall and its consumers.
Ritual inherits all applicable requirements and holds only game-specific additions.
The root `AGENTS.md` is the discovery entry point; this directory is not itself an
automatic instruction import. Follow its required reading before writing code.

## Reading routes

| Work | Read |
|---|---|
| Every implementation task | [Conventions](conventions.md), [maintenance](maintenance.md), [architecture](architecture.md) |
| Core ECS, reflection, lifetime | [ECS contract](contracts/ecs.md) |
| Plugin registration, initialization, dependencies | [Plugin contract](contracts/plugins.md) |
| Asset formats, import, compilation, dependencies | [Asset contract](contracts/assets.md) |
| Rendering, shaders, GPU resources | [Graphics contract](contracts/graphics.md) |
| Native host, WPF, authoring, previews | [Editor contract](contracts/editor.md) |
| CMake, builds, verification | [Build and verification](build-and-verify.md) |
| A recurring failure | [Pitfalls](pitfalls.md) |
| A substantial multi-step task | [Plan lifecycle](plans/README.md) |
| Why a boundary exists | [Decisions](decisions.md) |

References are task reading requirements, not a request to load every document
for every small change. When crossing repositories, read each root `AGENTS.md`
explicitly; sibling repositories do not inherit one another automatically.

## Where conversation updates go

Use [maintenance.md](maintenance.md) as the routing authority. Shared rules and
engine contracts are updated here even when the conversation starts in Ritual.
Game-only additions go in Ritual. Never weaken shared rules by adding a local
exception without an explicit user decision.

## Enforcement and references

- [Convention checker](checks/README.md): enforceable subset and legacy debt.
- [Orthodox C++ notes](references/orthodox-cpp.md): local reference notes and
  primary upstream links. They supplement, not replace, the project rules.
- [Source references](references/sources.md): provenance and discovery details.
- `.editorconfig`: authoritative whitespace and encoding configuration.

Keep these documents in version control. Keep build output, machine paths,
credentials, transcripts, and temporary investigation logs out of this directory.
Do not assume arbitrary `.codex/*.md`, skills, or config files are automatically
loaded by every Codex integration. Verify discovery in the client actually used.
