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
  agree with cooked data and host bindings. Shared CPU vertex records must use the
  same stride and attribute offsets in retained and transient/debug passes; reuse
  the layout definition rather than keeping debug-only copies that can drift.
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

## GRAPHICS-SHADOW-001 -- Camera-visible directional shadow coverage

Fit directional shadows to the actual viewport frustum and conservative scene
receiver/caster bounds. A distance-only square or fixed light-depth interval
can end inside a wide, elevated or zoomed-out view, exposing a false lighting
boundary across otherwise continuous vegetation/ground. Include deformation and
terrain height, retain off-view casters whose shadows reach visible receivers,
and align caster culling with the fitted light projection. Snap light-space
texels in a stable world basis. Verify aspect ratios, camera modes, zoom/height,
rotation and resize with actual shadow-visibility and beauty frames; grass
instance counts alone cannot prove shadow coverage.

## GRAPHICS-MATERIAL-001 -- Reflected material authoring

User direction, 2026-12-10: selecting a material shader discovers editable
parameters from the compiled shader through `bgfx::getShaderUniforms()` and
`bgfx::getUniformInfo()`. Copy name/type/count descriptors at the renderer
boundary; keep GPU handles and engine-owned lighting/view/shadow uniforms inside
graphics. Reflect both stages and reject incompatible duplicate declarations.
Provide controls for reflected vectors, matrices, arrays and texture samplers.
bgfx reflection does not supply defaults or sampler register locations: keep
defaults and sampler-slot conventions explicit, with a way to select custom slots.
Validate source bindings against current reflection before publishing GPU state;
failed material edits/uploads preserve the previous valid scene. Material and
texture resources follow the same owned-resource teardown as scene geometry.

## GRAPHICS-MATERIAL-002 -- PBR and specialized ground programs

User direction, 2026-12-10: forward materials retain independently chosen
programs. Keep ground anti-repetition and biome/road blending in dedicated ground
shaders. Metallic/roughness surfaces need an energy-conserving BRDF, registered
albedo/normal/AO/metallic/height sampling and explicit color-space conventions.
Height blending/displacement must share consistent coordinates and weights at
surface boundaries. Shadow geometry follows displacement. Remove overlapping
ground surfaces as a geometry problem; a small road lift may refine the result.
Validate texture-array/mesh budgets and release failed candidates atomically.

Ground anti-repetition must remain effective in close and full-area views. Vary
sampling orientation/scale and broad surface structure with registered material
channels and gradients. Filter displacement to mesh resolution and use suitable
smooth normals so the mesh itself does not create a repeating lighting pattern.

## GRAPHICS-MATERIAL-003 -- Authored water volumes

User direction, 2026-12-11: water has an independently selected, reflected
material on editable volume geometry, with physically meaningful transmission,
absorption, reflections and animated flow. Keep surface shading separate from
volume/bank construction and navigation samples. Opaque scene color and depth
must be captured before water. Never sample an active color/depth attachment;
use explicit view ordering and preserve foreground occlusion. Own capture,
flow-field, program and uniform resources in graphics, handle viewport resize
and minimized windows, and release partial uploads and replaced candidates.
Keep renderer-owned capture/view bindings out of material authoring controls.
Validate the actual rendered result as well as shader compilation.

Separate authored net river current from wind-driven waves on still/open bodies.
Expose current enablement/speed and optical darkness in water materials. Keep
flow direction, speed and foam tied to world-space water/bank data, independent
of tile orientation and viewport resolution. Respect distinct material/body
domains and exact current-off states. Verify flowing, reversed and current-off
animation; describe any steady-flow or shoreline-wave approximations honestly.

## GRAPHICS-VEGETATION-001 -- Material-driven terrain grass

User direction, 2026-12-11: dense grass uses separately selected materials and
anti-repetition sampling informed by precomputed grass visibility and texture
bombing. Keep where vegetation grows separate from its material appearance.
Authoring must expose the material; do not assume every ground material grows
grass. Respect authored region masks, water, roads, rooms and terrain height.
Track independent atlas/material dependencies and validate source identities.

For top-down consumers requesting full-view grass, keep detailed blades over the
entire camera footprint; remove distance/height fades and arbitrary first-N
instance truncation that can end inside the view. Cache stable world roots in
owned buffers and cull padded bounds outside the camera, including deformation
and shadow reach. Editor zoom-out may intentionally cost more. Enforce explicit
upload budgets through candidate failure rather than partial on-screen coverage.
Fixed game framing bounds visible work; do not claim unconditional fixed cost.

Bound carrier, texture and detail-cache upload work. Keep GPU and
copied eligibility data owned by the geometry candidate, including failed loads
and replacement. Match deformation, lighting and shadow geometry; depth must
represent the leaf/volume hit, not an invisible proxy. Preserve opaque capture
ordering for refractive water. Verify actual near/far frames, multiple material
types and cleanup. For animated vegetation, compare consecutive rendered frames
with a stationary camera and with camera movement; still screenshots cannot
validate temporal continuity. Wind must not expose discrete atlas directions,
texture-bomb patch boundaries or abrupt depth/normal winner changes. Keep
color, normals, depth and shadows consistent through those transitions.
Describe approximations honestly; a hybrid is not the exact
PoE implementation and the base field's constant lookup cost does not make an
entire instanced renderer constant-time.
