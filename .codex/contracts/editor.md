# Authoring editor contract

Applies to Frostfall's default editor and the game's own editor. Use the native
host/session + WPF + embedded runtime viewport architecture where an editor is
needed. Managed code follows C#/.NET conventions; native code follows the shared
Orthodox C++ rules. Existing STL/exception-heavy native code is cleanup debt.

- The editor is an asset authoring tool. It owns source documents, authored
  properties, validation, and compiler invocation. It is not a game-maker with
  a scripting system, packaging framework, or circular runtime dependency.
- Keep native session/document/engine state distinct from WPF presentation state.
  Define bridge encoding, argument validation, ownership, error returns, thread
  affinity, and shutdown on both sides. Do not pass native object ownership to UI.
- Keep saved document data, unsaved edits, undo/redo, compiled assets, and preview
  state distinct. Saving preserves GUID identity; duplication creates identity.
- Group a user action/stroke into one sensible undo operation. Do not accidentally
  discard dirty source edits during selection, regeneration, reload, or closing.
- Invoke asset tools explicitly, preserve diagnostics and exit status, and expose
  failures. Publish/reload only validated results; keep prior valid state usable.
- Preview the same implementation/data semantics used by runtime. Editable
  previews may apply unsaved authored data but must make compilation/publication
  boundaries clear. Avoid a separate generator with divergent behavior.
- Snapshot data for background work. Do not capture borrowed ECS/UI references.
  Cancel/discard stale results or queue the latest request; teardown must wait or
  cancel safely before destroying dependent resources.
- Embedded viewport ownership, resize, focus, input routing, child-window detach,
  GPU reload, and close ordering are real integration behavior, not just layout.
- Test relevant authoring actions, save/undo/redo, errors, compile/reload, and close.
  WPF build success does not establish that the native host or viewport works.
- Keep product-facing UI focused on authoring. Internal implementation details
  belong in diagnostics when they help the user make an authoring decision.
