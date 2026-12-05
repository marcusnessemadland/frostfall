# Orthodox C++ and bgfx/bx reference notes

Author: project-maintained reference notes. Reviewed 2026-12-05.
These are our own concise notes, not a verbatim copy of an upstream article.
The project's [conventions](../conventions.md) are the active requirements.

Primary background: Branimir Karadzic,
[Orthodox C++](https://bkaradzic.github.io/posts/orthodoxc%2B%2B/).

The relevant direction is restrained C-like implementation with visible control
flow, memory ownership, and failure handling. Prefer a small usable implementation
over a broad abstraction framework. Avoid exceptions, RTTI, streams, implicit
allocation through STL, gratuitous templates, and module-driven build complexity.
Adopt language features selectively when they reduce real implementation cost.
The article's historical compiler advice is not this project's compiler baseline;
Frostfall already configures C++20.

## Concrete project references

- `include/frost/allocator.h`: allocation interface, naming, wrapped parameter
  lists, explicit ownership and useful API documentation.
- `include/frost/error.h`: error results/context without C++ exceptions.
- `include/frost/handle.h`: typed handle representation and invalid states.
- `include/frost/ecs.h`: wrapper enums and supported generic ECS interfaces.
- Pinned bx `include/bx/allocator.h` and `include/bx/bx.h`, and pinned bgfx
  `include/bgfx/bgfx.h`: upstream examples already present under
  `plugins/graphics/3rdparty/bgfx/`.
- Engine `.editorconfig` and pinned bgfx `.editorconfig`: matching whitespace,
  encoding, indentation, and line-length conventions.

The upstream
[bgfx contribution guide](https://github.com/bkaradzic/bgfx/blob/master/CONTRIBUTING.md)
directs contributors toward focused changes, relevant example testing, and
EditorConfig. The
[bx repository](https://github.com/bkaradzic/bx) describes its platform-abstraction
role. Use local pinned code as the API reference instead of cloning another copy
of bgfx/bx or tracking mutable upstream master as a build requirement.

The prose reference is useful offline without importing an entire copyrighted
article or maintaining a second external repository. Retain links/attribution;
update the project rules deliberately rather than auto-importing upstream changes.
