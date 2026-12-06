# Shared accepted decisions

Active requirements live in conventions and contracts. This file records why
accepted choices exist; it is not another competing instruction list.

## ENG-001 -- Shared engine standard also governs games

Status: accepted. Source: explicit user direction, 2026-12-05.

All applicable engine guidance applies to Ritual and future consumers. Game
guidance is additive. Keep shared policy in Frostfall and link to it from the
game. Do not use Ritual's current coding style as an example or exception.

## ENG-002 -- Orthodox C++ and Frostfall/bgfx style

Status: accepted. Source: explicit user direction, 2026-12-05.

Use C-like, restrained C++ with explicit memory/error behavior. Frostfall core
and bgfx/bx are the references. C++20 remains the build standard; feature use
must simplify a concrete task. Existing exceptions/STL/stream/scoped-enum usage
is debt, not a competing standard. `conventions.md` holds the precise rules.

## ENG-003 -- Asset authoring and reusable runtime boundaries

Status: accepted. Source: user's engine/editor and Ritual requirements.

Keep the engine game-independent and editor-free runtime execution possible.
Editors author assets and invoke external compiler tools. Preserve GUID identity,
typed dependencies, source/cooked separation, and explicit ownership. Do not
turn the authoring editor into a game-maker with scripts or a packager.

## ENG-004 -- Generated work uses custom commands

Status: accepted. Source: explicit user correction in this conversation.

Generated work belongs in `add_custom_command` rules attached to ordinary
targets, not additional first-party custom targets. Account for incremental
inputs and deployment independently of executable relinking.

## Updating decisions

For a significant new decision, record ID, scope, user/source, reason, and the
active contract. Mark replaced decisions superseded and point to the replacement.
Do not log every code edit, speculative proposal, or temporary tool limitation.

## ENG-005 -- Flat namespaces and shared systems as plugins

Status: accepted. Source: explicit user correction, 2026-12-05.

Use one application namespace level. Shared systems belong in named plugins;
gameplay controllers stay in the host game's source. Eliminate catch-all preview
integration targets and unused runtime plugin registration.

## ENG-006 -- No repository-owned tests

Status: accepted. Source: explicit user correction, 2026-12-05.

All first-party tests and their CMake/CLI/UI integration are removed from engine
and game source. Codex may create temporary verification under build only.
Upstream vendored files remain upstream-owned; they are not application suites.
