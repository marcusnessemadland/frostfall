# ECS and lifetime contract

Shared by engine and games. Read `include/frost/ecs.h`, its inline API, reflection
API, and the owning implementation before changing these paths.

- Entities and their generations belong to their creating `World`. Check validity
  before accessing/despawning. Do not use an index alone as persistent identity
  or pass a live entity handle to another world.
- Components store entity data, resources store world/service state, and systems
  declare their reads/writes. Use the existing scheduling and structural-command
  facilities; do not build a parallel object/component registry for game logic.
- Borrowed component/resource references and query results have bounded lifetime.
  Do not keep them across structural changes, asynchronous work, or world teardown.
- Respect type move/destruction operations, allocator ownership, lifecycle hooks,
  and resource requirements. Do not memcpy owning components or bypass cleanup.
- Fixed simulation uses the fixed schedule/time resource. Keep time units explicit
  and do not update a state twice by registering it in overlapping schedules.
- Release entities, scene references, and asynchronous work before dependent
  asset/graphics services stop. Keep platform teardown last.
- Reflection is explicit metadata, not RTTI. Persist supported authored properties
  and stable asset/entity-reference representations, not raw pointers/handles.
- Keep authoring state and simulation state distinct. Runtime counters and preview
  edits must not leak into saved authored documents incidentally.

Preserve supported generic ECS APIs; Orthodox C++ does not require rewriting them.
For lifecycle changes, verify failure/partial-startup and shutdown paths as well
as the successful frame path.
