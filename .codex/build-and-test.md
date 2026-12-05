# Shared build and verification workflow

Applies to engine and consumer projects. Game supplements supply their commands;
they do not relax the verification principles or shared CMake conventions.
Commands below assume PowerShell and the engine source root. Use the configured
toolchain and build tree; do not overwrite an existing cache with unrelated
generator or platform settings.

## Prerequisites and configuration

- CMake 3.20+, a compatible C++20 toolchain, and required Git submodules.
- Windows WPF authoring needs the .NET 10 Windows x64 SDK and package restore.
- Inspect the real CMake options and target definitions before inventing a
  build/test command. Build directories and output configurations are distinct.
- Source changes belong in the source root. Keep artifacts and investigations
  under a build directory. Agent workspace configuration must allow the source
  roots; an instruction file cannot expand filesystem permissions.

Normal engine configuration/build recipes:

```powershell
cmake -S . -B build
cmake --build build --config Debug --target helloworld --parallel
```

For core-only compile checks, configure a separate build tree with examples and
plugins disabled, then build `frost`. Do not call that a runtime or editor test.

```powershell
cmake -S . -B build/core -DFROST_BUILD_EXAMPLES=OFF -DFROST_BUILD_PLUGINS=OFF
cmake --build build/core --config Debug --target frost --parallel
```

Native editor integration tests are declared in `plugins/editor/CMakeLists.txt`
and require the default editor/plugins and asset compiler targets:

```powershell
cmake -S . -B build -DFROST_BUILD_PLUGINS=ON -DFROST_BUILD_TOOLS=ON -DFROST_EDITOR=ON -DFROST_BUILD_EDITOR_TESTS=ON
cmake --build build --config Debug --target editor_tests --parallel
ctest --test-dir build/plugins/editor -C Debug -R editor_native --output-on-failure
```

Use the editor binary subdirectory because its CMake file enables testing locally;
do not assume the top-level CTest file exists in every engine configuration.
These are source-derived recipes, not a claim they were executed when this guide
was written. The root `HELLOWORLD_CONFIG_HEADLESS` option alone is not evidence
of a complete headless validation path; inspect the actual configured targets.
Never report a CTest run with no matching tests as successful coverage.

## Shared convention checks

```powershell
python .codex/checks/check-conventions.py --root .
python .codex/checks/test-conventions.py
```

The default check rejects additions beyond the legacy inventory. `--strict`
reports all current violations. See [checks/README.md](checks/README.md) before
working on the baseline. Consumers invoke this same checker with their root and
their own baseline. A prose rule not implemented in the checker needs review.

## Select checks by change

| Change | Minimum relevant evidence |
|---|---|
| Core/API/ECS/lifetime | Owning build plus meaningful affected tests/callers; runtime evidence when lifetime behavior changes |
| Native/WPF bridge | Native and managed build; exercise affected authoring operation, errors, and close/reload paths |
| Asset format/importer | Compiler and loader coverage; malformed/truncated input, GUID/dependency/version checks, actual asset round trip |
| Shader/renderer | Compile relevant shader profiles and inspect a rendered frame on the backend used; test other affected backends |
| CMake/generated work | Changed input rebuilds output, unchanged build skips it, asset-only deployment works, configuration restored |
| Game consumer integration | Engine and affected consumer compile/runtime path; no editor dependency for runtime-only execution |
| Documentation/checker | References, source facts, checker self-tests and both repository scans; no unrelated full native rebuild |

Run focused checks first. Broaden when failures or unresolved concerns justify
it, not by repeatedly rerunning every expensive suite. Do not add tests for
reversible low-impact edits solely to mirror the implementation.

## Reports and reusable tooling

Report exact commands/configuration and material gaps. Compilation does not
prove visual output, WPF operation, input hardware, or performance. Place
screenshots, timings, reproduction cases, and logs under the build directory.
Maintain reusable verification tools in source when justified; do not document
temporary scripts from an old agent session as permanent build prerequisites.

When testing another configuration, preserve the original settings and restore
them before handing back the project. Do not install a formatter or rewrite
code to a generic preset as a side effect of verification.
