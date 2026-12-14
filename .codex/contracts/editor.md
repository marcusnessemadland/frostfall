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

- Related 2D/3D authoring views must agree on world directions at the default
  camera heading. Keep renderer and picking matrices shared. Expose grid/guide
  depth testing independently of transform-handle visibility so users can choose
  occluded or through-geometry guides without losing editable handles.

## EDITOR-TOOLS-001 -- Direct composition tools

Composition selection must hit visible transformed mesh surfaces and choose the
nearest instance, rather than requiring its origin. Show transform handles after
selection, and support library drag/drop into the editable native viewport while
respecting native/WPF airspace. Group placement, transforms and brush strokes as
complete undo actions. Keep source transforms intact when previewing/cooking
bounds clipping.

Gizmos must remain usable across camera scales: keep a consistent screen size,
give handles generous pick targets and hover/active feedback, and use the same
geometry for drawing and picking. Lock the chosen constraint throughout a drag.
Avoid jumps when starting from off-grid transforms; snap movement deltas and scale
factors. Provide immediate art feedback with matching compiler math, one-action
undo, and a cancel path that restores the original state without adding history.
Keep camera gestures from interfering with a captured transform. Clear obsolete
hover/handles when the pointer or active tool leaves their context.

Place spatial tools inside their spatial viewport document and graph tools
inside the graph document, so docking/tab changes preserve tool ownership.
Use compact recognizable icons with accessible names, tooltips and shortcuts;
keep contextual creation/deletion in right-click actions rather than repeating
them in the toolbar.

Scope tools to the selected document type. Prefer a compact contextual tool
selector with shortcuts and cursor feedback, exposing brush options only for
paint tools. Do not repeat unrelated tools across document workflows. Keep
creation/deletion in contextual library/selection actions with keyboard support.
Distinguish the selected viewport document from panel keyboard focus when routing
library drops and toolbar commands. Preserve untouched numeric values behind
rounded inspector displays so readback cannot create extra edits/undo entries.

Context actions in hierarchical libraries target the clicked row. Resolve the
nearest item container and retain that selection when opening its menu; nested
assets must keep their own deletion/duplication commands and keyboard focus.

## EDITOR-SPATIAL-001 -- Author on the rendered content

Represent editable spatial data over the actual rendered art with selectable
handles and contextual tools. Keep camera modes in the same spatial workspace;
retain a distinct graph view when graph topology is authored. Storage bounds
must not force content into a filled square or rectangle. Growth should preserve
existing world positions and group dependent bounds/indices into one undo action.
