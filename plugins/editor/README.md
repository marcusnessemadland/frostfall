# Frostfall Editor

Optional Windows x64 authoring plugin with a native C++ bridge and WPF/AvalonDock shell. Engine, game plugins, and standalone compilers have no editor dependency. The editor has no game dependency.

## Build and launch

Install the .NET 10 x64 SDK and C++ build tools, then run from the repository root:

```powershell
cmake -S . -B build -DFROST_EDITOR=ON
cmake --build build --config Debug --target helloworld
.\build\Debug\helloworld.exe
```

There is one `helloworld` target. Configure with `-DFROST_EDITOR=ON` to define `FROST_EDITOR=1`, link the editor, and build the required asset compilers. Configure with `-DFROST_EDITOR=OFF` to define `FROST_EDITOR=0` and build the standalone game without the editor, .NET or WPF. The option defaults to OFF; existing build directories adopt their former `FROST_BUILD_EDITOR` value once. With the editor enabled, `--game` launches directly into the game.

The example's project root is `examples/helloworld`. Source assets live in `offline`; compiled assets live in `runtime`. The browser opens at the project root with those actual folder names. Existing binaries can be rebuilt in place by GUID and matching filename; new binaries mirror source-relative paths under runtime.

## Components and scene persistence

Components remain ordinary game or engine types:

```cpp
#include <frost/reflection.h>
struct PlayerComponent
{
    float health = 100;
    float speed = 5;
    frost::Entity target;
    FROST_REFLECT(PlayerComponent, health, speed, target);
};
```

The inspector, source scenes, prefabs, scene compiler, and runtime use this registry. Supported fields include arithmetic values, booleans, enums, strings, Vec3, quaternions, entity references, and registered asset handles. Types must be default/copy constructible and copy assignable. Only reflected fields are persisted; resource snapshots used by Play/Stop are separate from authored scene components.

Version 5 scenes store stable component and field names with values rather than native layouts. Standalone `scenec` preserves game-specific records without linking the game. Runtime resolves them against registered reflected types and validates fields before instantiation. Missing types and unknown fields are explicit loading errors. Existing version 4 binaries remain readable through the legacy decoder; new scene output uses reflection.

Entity references serialize scene keys and resolve independently for each spawned instance. Asset references serialize GUIDs and dependency types, then resolve to typed handles without editor callbacks. The editor emits asset-type metadata for custom handle fields automatically. Mesh material overrides retain their renderer-specific variant handling.

Quaternions are edited through three Euler-angle fields in degrees, using Frost's `toEuler` and `fromEuler` convention (ZYX rotation order). Source and binary scenes retain normalized quaternions.

## Dependency boundaries

- `frost`: ECS, math, reflection, settings, and core utilities; no editor or game dependency.
- Device/graphics/scene plugins: input, rendering, asset resources, and reflected scene instantiation; depend on runtime libraries only.
- Game plugins: declare components and systems against runtime APIs; no editor types or UI headers.
- `scenec`, `meshc`, `texturec`, `materialc`, `unrealc`: standalone native tools; no editor or game linkage.
- Editor native library: depends on core and runtime plugins; discovers game-defined types through reflection, without including game headers.
- WPF shell: depends on the editor bridge and AvalonDock. It embeds the existing renderer window.
- `helloworld`: composition root for runtime/game plugins, with the generic editor added only when `FROST_EDITOR=1`.

WPF owns the window/dispatcher. Native `App` owns ECS, plugins, and rendering. A private same-process function table joins them; changes received during a frame are queued until the frame boundary. Play/Stop controls the engine SimulationResource. Gameplay systems use frost::simulationRunning as an ordinary run condition; the host supplies no editor callback.

The example host currently composes plugins at build time. Game reflection is available because its plugin is registered in that host; the editor does not discover or hot-reload arbitrary game DLLs. The native editor session owns source documents, authored values, undo/redo, compiler jobs, and Play/Stop snapshots. The WPF shell presents that state and sends commands; it does not own a second ECS world.

## Authoring workflow

glTF → `unrealc` → named `.asset` descriptions plus source meshes/images under `offline` → compiler tools → GUID-linked `.bin` assets under `runtime` → runtime scene loader → ECS entities.

`unrealc` uses glTF mesh/material/image names, sanitizes filenames, resolves collisions, and retains sharing. `--rename-only` migrates older numbered exports while preserving GUIDs, settings, and generated mesh buffer references.

The example's migrated sources retain their GUIDs. Seven unused desert descriptions with unavailable or invalid image dependencies were preserved outside the source tree in `build/editor-pipeline-work/unavailable-source-backup`; its manifest records their original paths. The full original descriptions are backed up under `build/editor-pipeline-work/source-description-backup`. The active source tree contains 1,678 descriptions.

Compile works on a source folder, a description, or a raw source file with a matching description. It orders all required descriptions by GUID dependencies and builds missing runtime binaries, including missing dependencies of an existing scene. Recompile forces the selected assets and their dependencies to rebuild. Both operations also have All variants in the Assets menu. Makefiles and other files without asset descriptions are skipped during folder compilation.

The editor chooses `scenec`, `meshc`, `texturec` or `materialc` from each description. Compiler jobs run asynchronously; each result is staged and published only on success. The runtime index refreshes after the batch. Source saves rebuild their affected binary even when it already exists. Binaries are never edited directly.

Output docks below the viewport and streams compiler output, tool names, progress, skipped-binary summaries, and errors. It is also available under View → Output. Log polling transfers only new entries; the native and displayed histories are bounded. Clear empties the displayed text, and Follow output controls automatic scrolling. Older saved docking layouts gain the Output panel automatically.

The editor always starts with an empty Untitled scene. Open a scene from the asset browser or File menu, or create a new scene. Saving an untitled scene prompts for a source filename. After clearing runtime, compile `offline/courtyard` or `offline/desert` before opening their scenes. Standalone `helloworld --game` loads `courtyard.bin`, including runtime subdirectories. Mesh/material/texture GPU resources currently require restarting after rebuild; there is no automatic hot reload.

## Interaction

- Right mouse + WASD flies the editor camera; Q/E moves vertically, Shift boosts, F focuses selection. W/E/R selects transform tools.
- Edit → Editor Settings changes camera speed, Shift multiplier, and sensitivity. Preferences persist per project on this computer; defaults are 2 units/second, 4× boost, and sensitivity 1.
- Game selects the game camera; Play runs simulation. Both actions transfer focus to the embedded viewport. Leaving the application suppresses input.
- Stop restores reflected component/resource snapshots and reapplies deliberate authored edits. It does not rewind unrelated external gameplay side effects.
- Vec3 and rotation fields use separate numeric boxes. The inspector distinguishes authored values from values changed by running systems.
- Asset drags must start on a file row and cross the platform threshold. Scrollbars, headers, and search fields do not initiate drags. Internal asset drags are distinct from external imports.
- Column headers sort by name/type. Makefiles, hidden files, and compiler logs are excluded.
- Search uses cached metadata and a short debounce. Matching is case insensitive. Asset-category prefixes (`SM_`, `M_`, `MI_`, `T_`) match the beginning of a filename; other tokens use literal substring matching, including names such as `dining_chair`. Directory names do not make unrelated files match. Assets → Refresh rescans external changes.
- Ctrl+S saves the active authored scene/asset; Ctrl+Shift+S saves the scene under a new name. Ctrl+Z/Y undo/redo. Docking and window placement persist per project.

## Verification

```powershell
cmake -S . -B build -DFROST_EDITOR=ON -DFROST_BUILD_EDITOR_TESTS=ON
cmake --build build --config Debug --target editor_tests
.\build\Debug\editor_tests.exe
```

Tests cover authored/live values, custom reflected components through standalone compilation and runtime instantiation, per-instance entity links, asset handles, Euler editing, texture publication, folder and dependency compilation, Compile/Recompile behavior, atomic compiler failures, incremental output, history, browser filtering, and virtual-gamepad focus transitions. Optional source/runtime arguments exercise Compile All against a real source tree and separate output directory. Adding `--verify-output` validates an existing complete cook, checks every source GUID has a binary, and loads/instantiates each scene without recompiling.

AvalonDock and bgfx embedded debug-line shaders retain their original licenses.

## Inspector, hierarchy and visibility

The asset list uses small Windows symbol-font icons before filenames. `*` marks missing/outdated asset binaries; successful builds store a source signature beside each binary. The marker tracks unsaved description edits and direct source-file timestamps. External source edits trigger a debounced refresh; Compile still skips existing binaries, while Recompile rebuilds them.

Component fields show **Saved**, **Value**, and **Live value**. Saved remains the last loaded/saved reference, Value is editable authoring state, and Live value is the current ECS value. A dash means the field has no saved authoring value. Mixed booleans display a filled square plus **Mixed**; clicking chooses ordinary On/Off values.

The hierarchy contains only entities loaded from source scenes or explicitly created/placed through editor actions. Code-created entities are outside the authoring model and have no hierarchy or inspector entries. The scene defines the world, including camera and lighting entities.

The eye toggles preview visibility, including descendants, without changing saved authoring data. Graphics uses a generic runtime VisibilityComponent for mesh, light, shadow and sky filtering; it has no editor dependency.

## Responsiveness and shutdown

The hierarchy is cached and versioned; unchanged selections no longer repaint every hierarchy item. Scene source selection shows metadata and an Open Scene button instead of constructing controls for every serialized field. Idle mouse moves no longer cross the native bridge, and transform drag moves are coalesced per frame. Vector controls avoid redundant value resets. Editor camera movement remains immediate and frame-driven, with the initial mouse sample reset when navigation starts or changes mode.

Imported courtyard/desert environment meshes are static, matching current unrealc output. Earlier copied descriptions omitted that flag and forced local shadows to render every frame. The saved level's inherited flags were corrected for known courtyard environment meshes; source snapshots before this task are retained under build/editor-authoring-work/before.

Closing defers once to a safe frame boundary, cancels the compiler process and queued jobs, discards incomplete staged output, and preserves source files and completed binaries. It does not wait for the entire batch. Normal unsaved-authoring prompts still apply.

Scene compilation reads an isolated source snapshot, so saving the authoring document cannot conflict with a running scene compiler. The standalone compiler also releases its input file before parsing. Saved documents use unique temporary files and atomic replacement; a failed replacement reports the Windows error and retains the temporary file for recovery. `Compiling*` indicates an active job; `Compiled successfully` is emitted only after validated output has been published.

The scene compiler and editor validate reflected record boundaries before publishing scene binaries. The editor opens source scenes directly and does not scan runtime scene binaries to discover world entities. Settings section lookups and compiler entity lookups are indexed to keep large imported scenes from repeatedly scanning the entire description.

## Scene ownership and sky authoring

The viewport tab shows Scene View (scene name). Entity-reference fields provide a name picker, a None entry, and hierarchy drag-and-drop. Only entities in the authored scene can be assigned; source files retain stable entity keys rather than runtime IDs.

SkyAtmosphereComponent renders a Hillaire atmosphere using transmittance, multiple-scattering, and sky-view lookup tables. A DirectionalLightComponent on the same entity supplies the sun direction, color, and intensity. Distances are kilometres and scattering coefficients are per kilometre; engine world units are metres. The atmosphere transform position places the ground origin. There is no moon or game-specific light synchronization.

Directional lights work independently of the atmosphere. With isStatic enabled their world direction, color, and intensity are captured once; switching it off resumes live updates. Direct shading and camera-dependent cascades still render every frame. DirectionalShadowResource selects the shadow-casting light; when unassigned, the first visible directional light is selected automatically.

SkyLightComponent captures HDR sky after the atmosphere pass. With isStatic enabled capture happens once; otherwise it happens every frame. Changing resolution recreates the cubemap. Color and intensity scale the sky radiance used by diffuse GI. Removing the atmosphere makes live captures black. Static captures retain their previous sky until capture is enabled again.

ProbeVolumeComponent defines one fixed diffuse DDGI grid. Add it to an entity and edit size (full local dimensions) and spacing (maximum world-space probe spacing); TransformComponent positions, rotates, and scales the volume, including parent transforms. The first visible volume supplies diffuse GI. Without a visible volume, GI rendering and its ray-scene uploads are skipped unless another ray consumer enables uploads. Courtyard authors a volume covering the building. Geometry outside the volume samples its closest boundary cell. Probes update every frame with software ray tracing; there are no camera-relative cascades or update intervals. Ray count, maximum distance, hysteresis, surface biases, intensity, and probe visualization are authored on the volume and saved with the scene.

Final lighting composes direct diffuse, direct specular, sky diffuse multiplied by authored material ambient visibility, bounced diffuse, and emissive. Sky and bounced probe irradiance have separate histories. A ray escaping to the captured sky contributes to sky diffuse; light arriving from geometry contributes to bounced diffuse, including sky light that has already reflected from a surface. Material AO affects sky diffuse without suppressing direct lighting, emissive, or bounced GI. Glossy indirect lighting is not implemented.

Graphics in the viewport's ImGui menu opens independent Preparation, GI, Shadows, and Debug views windows. They stay open while navigating; F1 toggles the menu bar. The GI window reports the active grid and storage; edit its quality and visualization in the volume inspector. Developer views include individual lighting terms, surface buffers, linear depth, shadow atlases, software ray normals, BVHs, and probe irradiance/distance/validity. Debug drawing and budget passes are isolated in pass_debug.h and named in RenderDoc.

The budget selector is inside the docked Scene View, with only Off, Light budget, Shadow budget, and Vertex budget. Material and lighting inspection stays in ImGui. Light budget retains numbered 32-pixel overlap tiles. Shadow budget is a continuous receiver heatmap showing shadow texel-comparison work at each visible pixel, including filtering, cascade blending, and static/dynamic sampling. The Shadows window separately reports shadow-map rendering work. Vertex budget shows smooth projected vertex density and white dots at visible vertices; its density includes submitted seams, instances, and occluded geometry. Its threshold is normalized to a 32-pixel neighborhood, not post-cache shader invocations. Green/yellow is within the adjustable budget, red is over, and magenta exceeds twice the limit. These diagnostics are counts, not GPU milliseconds. Changing them does not modify the scene.

Transform gizmos use thick screen-space lines, hover highlights, and arrowheads. The Move tool's colored squares constrain translation to XY, XZ, or YZ in World or Local space. Plane moves support snapping, multi-selection, parent transforms, undo/redo, and Escape to cancel.

DDGI distance moments approximate visibility. Probe spacing, placement, and surface biases affect occlusion quality; thin walls near grid-cell corners can still leak light. Fixed ray directions remove frame-dependent sampling noise, but do not make visibility exact.

Both courtyard and desert author Sky with TransformComponent, DirectionalLightComponent, SkyAtmosphereComponent, and SkyLightComponent, plus a Player with its camera/controller at that scene's Player_Start. Standalone play loads courtyard.bin. The editor starts with an empty new scene and opens source scenes only when requested. Engine and game systems have no editor dependency.

Outliner folders are editor metadata stored with the scene, without adding runtime entities or changing transform parents. Create them from Entity > Create Outliner Folder or a folder's context menu. Drag entities into a folder, drag folders to nest them, and use F2 to rename. Deleting a folder keeps its contents in its parent folder. Folder operations support undo/redo, source save/load, and prefab remapping. Courtyard uses Geometry, Light, and Game folders; empty import-only transforms were removed while preserving every mesh transform. The unused Player_Start orbit target was cleared for the flying camera.

Gizmo draw commands are queued during Update, before ImGui renders in PostUpdate. Projection/hit testing uses framebuffer coordinates, while ImGui drawing converts to logical coordinates for high-DPI viewports.

Directional light shaders accept linear RGB illuminance. With white color, intensity is normal-incidence illuminance: using lux as the lighting unit makes intensity numerically equal to lux. A tilted unshadowed surface receives intensity times the cosine of the incidence angle. For a colored light, multiply by linear Rec.709 luminance (0.2126 R + 0.7152 G + 0.0722 B). Skylight intensity is a multiplier on captured sky radiance: desired sky illuminance divided by the unscaled sky's hemispherical illuminance. That baseline changes with sun and atmosphere settings; it has no fixed lux conversion constant. Camera exposure multiplies displayed lighting by 2^exposure independently of these input values.
