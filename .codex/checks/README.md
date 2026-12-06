# Shared convention checks

Run from an engine or consumer source root:

```powershell
python <engine>/.codex/checks/check-conventions.py --root .
```

Replace `<engine>` with `.` in Frostfall or the actual `FROST_DIR` in a consumer.
`check-conventions.ps1` is an optional PowerShell entry point for the engine.
Python 3.10+ and its standard library are sufficient; no packages are installed.

## What is enforced

- CXX-001: scoped enum declarations (`enum class` / `enum struct`).
- CXX-002: stream-based C++ headers.
- CXX-003: C++ exceptions, excluding legacy ABI `throw()` declarations.
- CXX-004: language RTTI expressions.
- CXX-005: a documented list of allocating STL/ownership/task/filesystem types.
- CXX-006: C++ wrappers for C runtime headers.
- CXX-008: nested, qualified, or anonymous C++ namespace definitions.
- WORK-002: source-owned test files and CMake test registration.
- BUILD-001: first-party `add_custom_target` calls, case-insensitively.

The lexical scanner masks comments, normal/raw strings and character literals,
and CMake quoted/bracket arguments. It is not an AST, preprocessor, formatter,
or architecture proof. It does not verify every enum wrapper, naming convention,
allocator behavior, hidden allocation, macro expansion, alias, dependency cycle,
or runtime/editor boundary. Those still need review and relevant build-local verification.

C++ files and CMake definitions are scanned. Managed C#, scripts, docs, generated
amalgamations, compiled shader headers (`*.bin.h`, `*.bin.cpp`), `.codex`,
build/output trees, and vendored code are excluded.
See `CPP_SUFFIXES` and `EXCLUDED` in the checker for exact coverage. Add a fixture
and review scope before changing these lists; do not exclude failing first-party
directories to make the results green.

## Legacy debt and failure behavior

`legacy-baseline.json` inventories existing violations. The default command fails
on additions beyond the inventory, including extra duplicate occurrences. Moving
unchanged debt to another line in the same file is tolerated; moving/renaming it
into another file or changing its code is not automatically grandfathered.
Fingerprints use masked normalized code lines, not diagnostic line numbers.

```powershell
python .codex/checks/check-conventions.py --root . --strict --report build/conventions-all.json
```

Strict mode fails while any debt exists. A passing normal scan means zero new
detected violations, not that the existing code meets the desired standard.
The baseline file is machine-read inventory, not mandatory startup reading.

Initial inventory creation uses `--write-baseline <new-file>` and refuses to
overwrite an existing baseline. Do not run it during routine implementation.
After authorized cleanup, `--prune-baseline` removes resolved occurrences and
refuses to proceed if new violations exist. Never regenerate debt to hide a new
violation. Exit codes: 0 pass/inventory, 1 new violations, 2 setup/validation error.

These checks are available locally; they are not claimed to be wired into CMake,
Git hooks, or CI. The root instructions require running them for relevant edits.
Integrating a build/CI gate can be a separate focused change without adding a
custom target or changing publication settings.

Checker verification fixtures must be created under build only (WORK-002).
