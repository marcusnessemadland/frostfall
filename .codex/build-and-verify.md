# Shared build and verification workflow

Applies to engine and consumer projects. Follow shared conventions, especially
WORK-002: tests created by Codex belong only under the active build directory.
No first-party test source, CTest registration, test target, or test option belongs
in either repository. Keep all harnesses, fixtures, and reports under build so
they disappear with that directory. Preserve third-party dependency source.

## Build recipes

Use CMake 3.20+, the configured C++20 toolchain and required Git submodules.
Windows authoring needs the .NET 10 Windows x64 SDK and package restore.
Commands below assume PowerShell and the engine source root:

```powershell
cmake -S . -B build
cmake --build build --config Debug --target helloworld --parallel
```

For a core compile check, use a separate build tree with plugins/examples off:

```powershell
cmake -S . -B build/core -DFROST_BUILD_EXAMPLES=OFF -DFROST_BUILD_PLUGINS=OFF
cmake --build build/core --config Debug --target frost --parallel
```

Inspect actual options and targets before choosing a command. Preserve existing
generator/configuration settings and restore temporary configuration changes.
Never invent a named test target. Compilation alone proves neither runtime nor
editor/GPU behavior. Keep source-root permissions distinct from build artifacts.

## Convention checks

```powershell
python .codex/checks/check-conventions.py --root .
```

This static engineering check detects a documented subset of rules and new
violations beyond existing debt. See [checker coverage](checks/README.md).
Use `--strict --report build/conventions-all.json` for an unfiltered debt report.
Never regenerate a baseline to hide new violations. For checker changes, write
any verification fixtures under build; no suite is kept alongside the checker.

## Select meaningful verification

- Core/ECS/lifetime: compile affected code/callers; exercise actual lifecycle
  behavior when changed, using a temporary harness under build if useful.
- Native/WPF bridge: build managed/native code and exercise the affected authoring,
  save/undo/compile/reload/close/error behavior.
- Asset formats: compiler/loader round trips and malformed/dependency/version
  cases, with temporary fixtures and outputs under build.
- Graphics: compile relevant shader profiles and inspect a rendered frame on
  affected backends; report which actually ran.
- CMake: verify changed inputs rebuild, unchanged inputs skip work, and asset-only
  deployment works without relying on executable relinking.
- Consumer composition: verify runtime-only execution without authoring services
  and meaningful plugin initialization/teardown.
- Guidance: validate references, checker behavior using build-local fixtures, and
  both repository scans. A native rebuild is unnecessary for prose-only changes.

Run focused verification and broaden only for unresolved concerns or failures.
Report actual commands/configuration, results, and material gaps. Do not claim
physical controller coverage from synthetic input or performance from compilation.
Do not retain temporary verification scripts as repository prerequisites.
