/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_GRAPHICS_MESH_BVH_H
#define FROST_GRAPHICS_MESH_BVH_H

#include "bvh.h"
#include <bgfx/bgfx.h>

namespace frost
{
	struct RayVertex
	{
		Vec3 position;
		float u;
		Vec3 normal;
		float v;
	};
	struct RayTriangle
	{
		uint32_t vertices[3], section;
	};
	static_assert(sizeof(RayVertex) == 32 && sizeof(RayTriangle) == 16);
	struct MeshBvh
	{
		Bvh tree;
		std::vector<RayVertex> vertices;
		std::vector<RayTriangle> triangles;
	};
	static uint64_t meshBvhBytes(const MeshBvh& _mesh)
	{
		return uint64_t(_mesh.vertices.capacity()) * sizeof(RayVertex) +
			uint64_t(_mesh.triangles.capacity()) * sizeof(RayTriangle) +
			uint64_t(_mesh.tree.nodes.capacity()) * sizeof(BvhNode) +
			uint64_t(_mesh.tree.primitives.capacity()) * sizeof(BvhPrimitive) +
			uint64_t(_mesh.tree.slots.capacity() + _mesh.tree.masks.capacity()) * sizeof(uint32_t);
	}
	static Aabb triangleBounds(const MeshBvh& _mesh, uint32_t _triangle)
	{
		const RayTriangle& triangle = _mesh.triangles[_triangle];
		const Vec3 a = _mesh.vertices[triangle.vertices[0]].position;
		const Vec3 b = _mesh.vertices[triangle.vertices[1]].position;
		const Vec3 c = _mesh.vertices[triangle.vertices[2]].position;
		return { min(a, b, c), max(a, b, c) };
	}
	static void appendMeshBvh(MeshBvh& _mesh, const void* _vertices, uint32_t _numVertices,
		const bgfx::VertexLayout& _layout, const void* _indices, uint32_t _numIndices,
		uint8_t _indexSize, uint32_t _section)
	{
		const uint32_t base = uint32_t(_mesh.vertices.size());
		for (uint32_t ii = 0; ii < _numVertices; ++ii)
		{
			float position[4], normal[4], uv[4];
			bgfx::vertexUnpack(position, bgfx::Attrib::Position, _layout, _vertices, ii);
			bgfx::vertexUnpack(normal, bgfx::Attrib::Normal, _layout, _vertices, ii);
			bgfx::vertexUnpack(uv, bgfx::Attrib::TexCoord0, _layout, _vertices, ii);
			_mesh.vertices.push_back({ { position[0], position[1], position[2] }, uv[0],
				{ normal[0] * 2.0f - 1.0f, normal[1] * 2.0f - 1.0f, normal[2] * 2.0f - 1.0f },
				uv[1] });
		}
		for (uint32_t ii = 0; ii < _numIndices; ii += 3)
		{
			RayTriangle triangle = { {}, _section };
			for (uint8_t jj = 0; jj < 3; ++jj)
			{
				uint32_t index = 0;
				memCopy(&index, (const uint8_t*)_indices + (ii + jj) * _indexSize, _indexSize);
				triangle.vertices[jj] = base + index;
			}
			const uint32_t index = uint32_t(_mesh.triangles.size());
			_mesh.triangles.push_back(triangle);
			_mesh.tree.primitives.push_back({ triangleBounds(_mesh, index), index });
		}
	}
	static bool intersectTriangle(const Vec3& _origin, const Vec3& _direction, const Vec3& _a,
		const Vec3& _b, const Vec3& _c, float _near, float _far, bool _cull, float& _distance,
		float& _u, float& _v)
	{
		const Vec3 ab = sub(_b, _a), ac = sub(_c, _a), p = cross(_direction, ac);
		const float determinant = dot(ab, p);
		if (0.0f == determinant || (_cull && determinant <= 0.0f)) { return false; }
		const float inverse = 1.0f / determinant;
		const Vec3 offset = sub(_origin, _a), q = cross(offset, ab);
		_u = dot(offset, p) * inverse;
		_v = dot(_direction, q) * inverse;
		_distance = dot(ac, q) * inverse;
		return _u >= 0.0f && _v >= 0.0f && _u + _v <= 1.0f && _distance >= _near &&
			_distance <= _far;
	}

} // namespace frost

#endif // FROST_GRAPHICS_MESH_BVH_H
