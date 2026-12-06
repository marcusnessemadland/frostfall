# Frostfall instructions

These instructions and the documents below govern Frostfall and projects using
Frostfall, including Ritual. Their scope is not limited to the engine repository.

Before editing, read these files in order:

1. `.codex/conventions.md` -- shared coding, build, and ownership rules.
2. `.codex/maintenance.md` -- where to record corrections during conversations.
3. `.codex/architecture.md` -- dependency boundaries and source map.
4. The relevant contracts and commands indexed by `.codex/README.md`.

Apply these requirements to new and changed work. Existing violations, including
recently generated code, are cleanup debt, not permission to repeat that style.
Use Frostfall core and bgfx/bx as references; do not use Ritual as a style example.

Durable user corrections belong in the authoritative shared document during the
same authorized task. Update an existing rule instead of accumulating conflicting
notes. Do not write during a planning-only or explicitly read-only task. Current
user instructions take precedence over these repository instructions.

Use `.codex/build-and-verify.md` to select relevant validation. Run the shared
convention check after C++ or CMake edits. It detects a defined subset of rules;
a passing result does not certify all coding or architectural requirements.

Do not modify unrelated work or clean up the legacy baseline incidentally.
Instruction files do not grant filesystem permissions or authorize publishing.

Shared systems use plugins; application namespaces stay flat. Keep all tests
Codex creates under build only; do not retain source test suites or test targets.
