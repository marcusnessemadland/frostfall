/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_GRAPHICS_MESH_SKIN_H_HEADER_GUARD
#define FROST_GRAPHICS_MESH_SKIN_H_HEADER_GUARD

#include <stdint.h>
#include <stddef.h>

namespace frost
{
	struct MeshSkinBinding
	{
		char name[256];
		float inverseBind[16];
	};

	/// Borrowed while the mesh is live. Matrices are column-major.
	/// For a joint model matrix J, deform cooked vertices with
	/// sourceToMesh * J * inverseBind * inverse(sourceToMesh).
	struct MeshSkinView
	{
		const MeshSkinBinding* bindings = NULL;
		uint16_t count = 0;
		float sourceToMesh[16] = {};
	};
}
#endif // FROST_GRAPHICS_MESH_SKIN_H_HEADER_GUARD
