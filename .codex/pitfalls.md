# Shared verified pitfalls

Applies to consumers too. Add entries only for verified recurring problems.
Keep symptoms, cause, remedy, and affected area concrete.

## Instructions missing in build-directory sessions

Codex discovery depends on client/project root and working directory. A sibling
engine guide or arbitrary `.codex/README.md` is not implicitly imported. Use the
root entry point, explicit cross-repository reading, and verify loading in a fresh
session. Check source-root write access separately from instruction discovery.

## Tooling code mistaken for the desired C++ style

Some current editor/tools and Ritual code use exceptions, allocating STL, streams,
or scoped enums. The user has explicitly rejected this as the reference style.
Use the shared conventions and selected core/bgfx examples. Inventory violations
for authorized cleanup; never grow them or regenerate the baseline to hide them.

## Generated assets stale despite a successful native build

An executable `POST_BUILD` copy runs only when that target's build event runs.
Asset-only edits need an output/dependency rule that deploys the changed asset
without relying on relinking. An unchanged build must skip both cooking and
deployment. Include tool binaries in the dependency/signature scheme.

## Managed SDK resolution contaminated by IDE environment

The default editor custom command clears inherited `MSBuildSDKsPath` and
`DOTNET_MSBUILD_SDK_RESOLVER_SDKS_DIR` and sets task-local .NET/package paths.
Inspect this command before diagnosing missing SDKs or changing global settings.

## Installed bgfx API differs from examples

Use the pinned headers and compiler tool source. In this checkout, swap-chain
reset and shader profile details have differed from older examples. Compile
actual shaders and inspect a frame; building the C++ host does not validate them.

## Asset geometry and semantic coordinates disagree

Frostfall's OBJ importer converts source handedness. Generated meshes must account
for it; symmetric cubes can conceal an error that mirrors road turns or banks.
Check an asymmetric cooked mesh against its intended key/hull orientation.

## GUI automation returns before a requested action completes

An automation button invocation can queue UI work. Wait for a completion signal,
new export timestamp/revision, or state change before reading output. A fixed
sleep and an old report can produce an incorrect test result. Report actual UI
and renderer evidence separately; native viewport pixels may not be captured by
a WPF visual-tree image.
