/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_RAY_SCENE_SH
#define FROST_RAY_SCENE_SH

#include <bgfx_compute.sh>

BUFFER_RAW_RO(b_rayScene, 0);

// Matches ray_scene.h. All addresses are uint32 word offsets, including on Metal.
uint rayUint(uint _offset)
{
	return rawLoadUint(b_rayScene, _offset);
}
float rayFloat(uint _offset)
{
	return rawLoadFloat(b_rayScene, _offset);
}
vec3 rayVector(uint _offset)
{
	return vec3(rayFloat(_offset), rayFloat(_offset + 1u), rayFloat(_offset + 2u));
}

bool rayBounds(vec3 _origin, vec3 _direction, uint _node, float _near, float _far)
{
	vec3 lo = rayVector(_node), hi = rayVector(_node + 3u);
	for (int axis = 0; axis < 3; ++axis)
	{
		if (_direction[axis] == 0.0)
		{
			if (_origin[axis] < lo[axis] || _origin[axis] > hi[axis]) { return false; }
		}
		else {
			float a = (lo[axis] - _origin[axis]) / _direction[axis],
				  b = (hi[axis] - _origin[axis]) / _direction[axis];
			_near = max(_near, min(a, b));
			_far = min(_far, max(a, b));
			if (_near > _far) { return false; }
		}
	}
	return true;
}
vec3 rayTransform(uint _matrix, vec3 _value, float _w)
{
	return rayVector(_matrix) * _value.x + rayVector(_matrix + 4u) * _value.y +
		rayVector(_matrix + 8u) * _value.z + rayVector(_matrix + 12u) * _w;
}
int rayAlphaAddress(int _value, int _size, uint _sampler, uint _clamp, uint _mirror)
{
	if ((_sampler & _clamp) != 0u) { return clamp(_value, 0, _size - 1); }
	int period = (_sampler & _mirror) != 0u ? _size * 2 : _size;
	int value = (_value % period + period) % period;
	return value < _size ? value : period - value - 1;
}
float rayAlphaTexel(uint _material, ivec2 _pixel)
{
	uint samplerFlags = rayUint(_material + 6u);
	int width = int(rayUint(_material + 4u)), height = int(rayUint(_material + 5u));
	int x = rayAlphaAddress(_pixel.x, width, samplerFlags, 1u, 4u),
		y = rayAlphaAddress(_pixel.y, height, samplerFlags, 2u, 8u);
	uint index = uint(y * width + x);
	return float((rayUint(rayUint(_material + 3u) + index / 4u) >> ((index % 4u) * 8u)) & 255u) /
		255.0;
}
float rayAlphaCoordinate(float _value, uint _sampler, uint _clamp, uint _mirror)
{
	if ((_sampler & _clamp) != 0u) { return clamp(_value, 0.0, 1.0); }
	float period = (_sampler & _mirror) != 0u ? 2.0 : 1.0;
	float value = fract(_value / period) * period;
	return value > 1.0 ? 2.0 - value : value;
}
bool rayAccept(uint _material, vec2 _uv)
{
	if ((rayUint(_material + 2u) & 1u) == 0u) { return true; }
	float alpha = 1.0;
	if (rayUint(_material + 3u) != 0xffffffffu)
	{
		uint flags = rayUint(_material + 6u);
		vec2 uv = vec2(
			rayAlphaCoordinate(_uv.x, flags, 1u, 4u), rayAlphaCoordinate(_uv.y, flags, 2u, 8u));
		vec2 pixel = uv * vec2(float(rayUint(_material + 4u)), float(rayUint(_material + 5u)));
		if ((rayUint(_material + 6u) & 16u) != 0u)
		{
			alpha = rayAlphaTexel(_material, ivec2(floor(pixel)));
		}
		else {
			vec2 top = floor(pixel - 0.5), blend = pixel - 0.5 - top;
			ivec2 p = ivec2(top);
			alpha = mix(mix(rayAlphaTexel(_material, p), rayAlphaTexel(_material, p + ivec2(1, 0)),
							blend.x),
				mix(rayAlphaTexel(_material, p + ivec2(0, 1)),
					rayAlphaTexel(_material, p + ivec2(1, 1)), blend.x),
				blend.y);
		}
	}
	return alpha * rayFloat(_material) >= rayFloat(_material + 1u);
}
bool rayTriangle(vec3 _origin, vec3 _direction, vec3 _a, vec3 _b, vec3 _c, float _near, float _far,
	bool _cull, out vec3 _hit)
{
	vec3 ab = _b - _a, ac = _c - _a, p = cross(_direction, ac);
	float determinant = dot(ab, p);
	if (determinant == 0.0 || (_cull && determinant <= 0.0)) { return false; }
	float inverse = 1.0 / determinant;
	vec3 offset = _origin - _a, q = cross(offset, ab);
	float u = dot(offset, p) * inverse, v = dot(_direction, q) * inverse,
		  distance = dot(ac, q) * inverse;
	_hit = vec3(distance, u, v);
	return u >= 0.0 && v >= 0.0 && u + v <= 1.0 && distance >= _near && distance <= _far;
}
struct RayHit
{
	uvec4 ids;	   // Entity, generation, canonical tri, section. Miss: entity = UINT32_MAX.
	vec3 distance; // t, barycentric u, barycentric v.
	uint material;
	vec3 normal;
	vec2 uv;
};
RayHit traceRay(vec3 _origin, vec3 _direction, float _near, float _far, uint _mask, uint _flags)
{
	RayHit hit;
	hit.ids = uvec4(0xffffffffu, 0u, 0xffffffffu, 0u);
	hit.distance = vec3(_far, 0.0, 0.0);
	hit.material = 0xffffu;
	hit.normal = vec3_splat(0.0);
	hit.uv = vec2_splat(0.0);
	if (!(_near >= 0.0) || !(_far >= _near) || _far > 3.402823466e38 ||
		dot(_direction, _direction) == 0.0 ||
		!all(lessThanEqual(abs(_origin), vec3_splat(3.402823466e38))) ||
		!all(lessThanEqual(abs(_direction), vec3_splat(3.402823466e38))))
	{
		return hit;
	}
	for (uint tree = 0u; tree < 2u; ++tree)
	{
		uint nodes = rayUint(tree * 2u), primitives = rayUint(tree * 2u + 1u);
		if (nodes == 0xffffffffu) { continue; }
		uint stack[64];
		int count = 1;
		stack[0] = 0u;
		while (count > 0)
		{
			uint node = nodes + stack[--count] * 8u;
			if (!rayBounds(_origin, _direction, node, _near, hit.distance.x)) { continue; }
			uint first = rayUint(node + 6u), size = rayUint(node + 7u);
			if (size == 0u)
			{
				stack[count++] = first + 1u;
				stack[count++] = first;
				continue;
			}
			for (uint item = first; item < first + size; ++item)
			{
				uint entity = rayUint(primitives + item), instance = rayUint(rayUint(4u) + entity);
				if ((rayUint(instance + 20u) & _mask) == 0u) { continue; }
				uint geometry = rayUint(instance + 18u), materials = rayUint(instance + 19u);
				uint meshNodes = rayUint(geometry), meshPrimitives = rayUint(geometry + 1u);
				uint triangles = rayUint(geometry + 2u), vertices = rayUint(geometry + 3u),
					 sections = rayUint(geometry + 4u);
				vec3 origin = rayTransform(instance, _origin, 1.0),
					 direction = rayTransform(instance, _direction, 0.0);
				uint meshStack[64];
				int meshCount = 1;
				meshStack[0] = 0u;
				while (meshCount > 0)
				{
					uint meshNode = meshNodes + meshStack[--meshCount] * 8u;
					if (!rayBounds(origin, direction, meshNode, _near, hit.distance.x))
					{
						continue;
					}
					uint meshFirst = rayUint(meshNode + 6u), meshSize = rayUint(meshNode + 7u);
					if (meshSize == 0u)
					{
						meshStack[meshCount++] = meshFirst + 1u;
						meshStack[meshCount++] = meshFirst;
						continue;
					}
					for (uint primitive = meshFirst; primitive < meshFirst + meshSize; ++primitive)
					{
						uint id = rayUint(meshPrimitives + primitive), tri = triangles + id * 4u;
						uint a = vertices + rayUint(tri) * 8u,
							 b = vertices + rayUint(tri + 1u) * 8u,
							 c = vertices + rayUint(tri + 2u) * 8u;
						uint section = rayUint(tri + 3u),
							 material = materials + rayUint(sections + section) * 8u;
						vec3 distance;
						bool cull = (_flags & 2u) != 0u && (rayUint(material + 2u) & 2u) == 0u;
						if (!rayTriangle(origin, direction, rayVector(a), rayVector(b),
								rayVector(c), _near, hit.distance.x, cull, distance))
						{
							continue;
						}
						float u = distance.y, v = distance.z, w = 1.0 - u - v;
						vec2 uv = vec2(rayFloat(a + 3u), rayFloat(a + 7u)) * w +
							vec2(rayFloat(b + 3u), rayFloat(b + 7u)) * u +
							vec2(rayFloat(c + 3u), rayFloat(c + 7u)) * v;
						if (!rayAccept(material, uv)) { continue; }
						vec3 normal =
							rayVector(a + 4u) * w + rayVector(b + 4u) * u + rayVector(c + 4u) * v;
						vec3 worldNormal = vec3(dot(rayVector(instance), normal),
							dot(rayVector(instance + 4u), normal),
							dot(rayVector(instance + 8u), normal));
						hit.ids = uvec4(entity, rayUint(instance + 17u), id, section);
						hit.distance = distance;
						hit.material = rayUint(material + 7u);
						hit.uv = uv;
						hit.normal = dot(worldNormal, worldNormal) > 0.0 ? normalize(worldNormal)
																		 : vec3_splat(0.0);
						if ((_flags & 1u) != 0u) { return hit; }
					}
				}
			}
		}
	}
	return hit;
}

#endif // FROST_RAY_SCENE_SH
