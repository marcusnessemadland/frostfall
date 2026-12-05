# Graphics contract

Applies to the default engine renderer and custom game graphics plugins. The
game can choose a simpler rendering pipeline without choosing a different
ownership, validation, or coding standard.

- Use bgfx through the selected renderer plugin. Keep backend state and GPU
  handles owned by that service; keep game policy outside graphics submission.
- Obtain platform/display state through the device interface. Handle drawable
  size, minimized/zero-size cases, and supported swap-chain reset semantics.
- Use the pinned bgfx/bx/bimg APIs and actual shader compiler profiles. Shader
  inputs/varyings/uniforms, vertex layouts, texture interpretation, and state must
  agree with cooked data and host bindings.
- Validate every asset envelope/payload and referenced material/texture before
  creating resources. Keep defaults explicit; do not conceal corrupt assets.
- Define whether input memory is copied, referenced, or transferred and when it
  can be freed. Destroy partial GPU uploads on every failure path.
- Keep cache identity, resource reference counts, reload, and teardown consistent.
  Release scenes/entities before their referenced GPU services stop. Use bgfx's
  supported deferred resource destruction semantics.
- Do not assume submission order equals execution order; configure view ordering
  where correctness depends on it. Respect API/render thread affinity.
- Document camera/projection, units, matrix conventions, handedness, winding,
  color space, and normal/UV interpretation at boundaries.
- A graphics change requires relevant shader compilation and actual frame
  inspection. Report which backends ran. A prototype's simpler pass is a local
  implementation choice, not a reason to import the full default renderer.
