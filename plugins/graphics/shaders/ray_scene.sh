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

vec3 rayInverse(vec3 _direction)
{
	return vec3(_direction.x != 0.0 ? 1.0 / _direction.x : 0.0,
		_direction.y != 0.0 ? 1.0 / _direction.y : 0.0,
		_direction.z != 0.0 ? 1.0 / _direction.z : 0.0);
}
bool rayBounds(vec3 _origin, vec3 _direction, vec3 _inverse, uint _node,
	float _near, float _far, out float _entry)
{
	_entry = _near;
	vec3 lo = rayVector(_node), hi = rayVector(_node + 3u);
	// Triangle bounds can have zero thickness. Expand them conservatively so
	// reciprocal rounding cannot open cracks at shared faces or edges.
	vec3 padding = max(abs(lo), abs(hi)) * 0.000001 + vec3_splat(0.00001);
	lo -= padding; hi += padding;
	vec3 a = (lo - _origin) * _inverse, b = (hi - _origin) * _inverse;
	vec3 entry = min(a, b), exit = max(a, b);
	bvec3 parallel = equal(_direction, vec3_splat(0.0));
	if (any(parallel))
	{
		vec3 outside = max(vec3(lessThan(_origin, lo)), vec3(greaterThan(_origin, hi)));
		if (dot(outside, vec3(parallel)) > 0.0) { return false; }
		entry = mix(entry, vec3_splat(-3.402823466e38), parallel);
		exit = mix(exit, vec3_splat(3.402823466e38), parallel);
	}
	_near = max(_near, max(entry.x, max(entry.y, entry.z)));
	_far = min(_far, min(exit.x, min(exit.y, exit.z)));
	_entry = _near;
	return _near <= _far;
}
bool rayBounds(vec3 _origin, vec3 _direction, vec3 _inverse, uint _node, float _near, float _far)
{
	float entry;
	return rayBounds(_origin, _direction, _inverse, _node, _near, _far, entry);
}
vec3 rayTransform(uint _matrix, vec3 _value, float _w)
{
	return rayVector(_matrix) * _value.x + rayVector(_matrix + 4u) * _value.y +
		rayVector(_matrix + 8u) * _value.z + rayVector(_matrix + 12u) * _w;
}
int rayAlphaAddress(int _value, int _size, uint _sampler, uint _clamp, uint _mirror)
{
	// UVs are normalized before filtering. Only the one-texel border needs addressing.
	bool edge = (_sampler & (_clamp | _mirror)) != 0u;
	if (_value < 0) { return edge ? 0 : _size - 1; }
	if (_value >= _size) { return edge ? _size - 1 : 0; }
	return _value;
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
	// Shared-edge barycentrics can differ by a few ULPs after GPU contraction.
	// Accept that rounding margin and project the attributes back onto the triangle.
	vec2 barycentric = max(vec2(u, v), vec2_splat(0.0));
	barycentric /= max(1.0, barycentric.x + barycentric.y);
	_hit = vec3(distance, barycentric);
	return u >= -0.000001 && v >= -0.000001 && u + v <= 1.000001 &&
		distance >= _near && distance <= _far;
}
struct RayHit
{
	uvec4 ids;	   // Entity, generation, canonical tri, section. Miss: entity = UINT32_MAX.
	vec3 distance; // t, barycentric u, barycentric v.
	uint material;
	vec3 normal;
	vec2 uv;
	vec3 geometricNormal;
	bool frontFace;
	bool doubleSided;
	float uvDensity;
};
RayHit raySurface(RayHit _hit, uint _instance, uvec4 _vertices, vec3 _direction)
{
	// Decode attributes once, after the closest accepted triangle is known.
	uint a = _vertices.x, b = _vertices.y, c = _vertices.z, material = _vertices.w, instance = _instance;
	vec3 ab = rayVector(b) - rayVector(a), ac = rayVector(c) - rayVector(a);
	vec3 geometric = cross(ab, ac), direction = rayTransform(instance, _direction, 0.0);
	_hit.frontFace = dot(geometric, direction) < 0.0;
	_hit.doubleSided = (rayUint(material + 2u) & 2u) != 0u;
	float u = _hit.distance.y, v = _hit.distance.z, w = 1.0 - u - v;
	vec3 normal = rayVector(a + 4u) * w + rayVector(b + 4u) * u + rayVector(c + 4u) * v;
	vec3 worldNormal = vec3(dot(rayVector(instance), normal), dot(rayVector(instance + 4u), normal),
		dot(rayVector(instance + 8u), normal));
	_hit.normal = dot(worldNormal, worldNormal) > 0.0 ? normalize(worldNormal) : vec3_splat(0.0);
	_hit.geometricNormal = normalize(vec3(dot(rayVector(instance), geometric),
		dot(rayVector(instance + 4u), geometric), dot(rayVector(instance + 8u), geometric)));
	vec2 uvA = vec2(rayFloat(a + 3u), rayFloat(a + 7u));
	vec2 uvB = vec2(rayFloat(b + 3u), rayFloat(b + 7u)), uvC = vec2(rayFloat(c + 3u), rayFloat(c + 7u));
	_hit.uv = uvA * w + uvB * u + uvC * v;
	_hit.material = rayUint(material + 7u);
	float density = max(length(uvB - uvA) / max(length(ab), 1e-6), length(uvC - uvA) / max(length(ac), 1e-6));
	_hit.uvDensity = density * max(length(rayVector(instance)),
		max(length(rayVector(instance + 4u)), length(rayVector(instance + 8u))));
	return _hit;
}
RayHit traceRay(vec3 _origin, vec3 _direction, float _near, float _far, uint _mask, uint _flags)
{
	RayHit hit;
	hit.ids = uvec4(0xffffffffu, 0u, 0xffffffffu, 0u);
	hit.distance = vec3(_far, 0.0, 0.0);
	hit.material = 0xffffu;
	hit.normal = vec3_splat(0.0);
	hit.uv = vec2_splat(0.0);
	hit.geometricNormal = vec3_splat(0.0);
	hit.frontFace = true;
	hit.doubleSided = false;
	hit.uvDensity = 0.0;
	if (!(_near >= 0.0) || !(_far >= _near) || _far > 3.402823466e38 ||
		dot(_direction, _direction) == 0.0 ||
		!all(lessThanEqual(abs(_origin), vec3_splat(3.402823466e38))) ||
		!all(lessThanEqual(abs(_direction), vec3_splat(3.402823466e38))))
	{
		return hit;
	}
	bool stop = false;
	uvec4 closest = uvec4_splat(0u); // Vertex addresses and material binding.
	uint closestInstance = 0u;
	vec3 inverseDirection = rayInverse(_direction);
	for (uint tree = 0u; tree < 2u && !stop; ++tree)
	{
		uint nodes = rayUint(tree * 2u), primitives = rayUint(tree * 2u + 1u);
		if (nodes == 0xffffffffu) { continue; }
		if (!rayBounds(_origin, _direction, inverseDirection, nodes, _near, hit.distance.x))
		{ continue; }
		uint index = 0u;
		while (!stop)
		{
			uint node = nodes + index * 8u;
			uint first = rayUint(node + 6u), size = rayUint(node + 7u);
			if (first == 0xffffffffu) { break; }
			bool visible = rayBounds(_origin, _direction, inverseDirection, node, _near, hit.distance.x);
			if (size == 0u)
			{
				index = visible ? index + 1u : first;
				continue;
			}
			++index;
			if (!visible) { continue; }
			for (uint item = first; item < first + size && !stop; ++item)
			{
				uint entity = rayUint(primitives + item), instance = rayUint(rayUint(4u) + entity);
				if ((rayUint(instance + 20u) & _mask) == 0u) { continue; }
				uint geometry = rayUint(instance + 18u), materials = rayUint(instance + 19u);
				uint meshNodes = rayUint(geometry), meshPrimitives = rayUint(geometry + 1u);
				if (meshNodes == 0xffffffffu) { continue; }
				uint triangles = rayUint(geometry + 2u), vertices = rayUint(geometry + 3u),
					 sections = rayUint(geometry + 4u);
				vec3 origin = rayTransform(instance, _origin, 1.0),
					 direction = rayTransform(instance, _direction, 0.0);
				vec3 inverse = rayInverse(direction);
				if (!rayBounds(origin, direction, inverse, meshNodes, _near, hit.distance.x))
				{ continue; }
				uint meshIndex = 0u;
				while (!stop)
				{
					uint meshNode = meshNodes + meshIndex * 8u;
					uint meshFirst = rayUint(meshNode + 6u), meshSize = rayUint(meshNode + 7u);
					if (meshFirst == 0xffffffffu) { break; }
					bool meshVisible = rayBounds(origin, direction, inverse, meshNode, _near, hit.distance.x);
					if (meshSize == 0u)
					{
						meshIndex = meshVisible ? meshIndex + 1u : meshFirst;
						continue;
					}
					++meshIndex;
					if (!meshVisible) { continue; }
					for (uint primitive = meshFirst; primitive < meshFirst + meshSize && !stop; ++primitive)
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
						if ((rayUint(material + 2u) & 1u) != 0u)
						{
							vec2 uv = vec2(rayFloat(a + 3u), rayFloat(a + 7u)) * (1.0 - distance.y - distance.z)
								+ vec2(rayFloat(b + 3u), rayFloat(b + 7u)) * distance.y
								+ vec2(rayFloat(c + 3u), rayFloat(c + 7u)) * distance.z;
							if (!rayAccept(material, uv)) { continue; }
						}
						hit.ids = uvec4(entity, rayUint(instance + 17u), id, section);
						hit.distance = distance;
						closest = uvec4(a, b, c, material);
						closestInstance = instance;
						stop = (_flags & 1u) != 0u;
					}
				}
			}
		}
	}
	if (hit.ids.x == 0xffffffffu || (stop && (_flags & 4u) != 0u)) { return hit; }
	if ((_flags & 4u) != 0u)
	{
		vec3 ab = rayVector(closest.y) - rayVector(closest.x), ac = rayVector(closest.z) - rayVector(closest.x);
		hit.frontFace = dot(cross(ab, ac), rayTransform(closestInstance, _direction, 0.0)) < 0.0;
		return hit;
	}
	return raySurface(hit, closestInstance, closest, _direction);
}

uint rayMaterial(uint _handle)
{
	return _handle == 0xffffu ? rayUint(7u) : rayUint(rayUint(6u) + _handle);
}
vec4 rayTexel(uint _offset, ivec2 _pixel, ivec2 _size, uint _flags, bool _srgb)
{
	int x = rayAlphaAddress(_pixel.x, _size.x, _flags, 1u, 4u);
	int y = rayAlphaAddress(_pixel.y, _size.y, _flags, 2u, 8u);
	uint texelWord = rayUint(_offset + uint(y * _size.x + x));
	vec4 color = vec4(float(texelWord & 255u), float((texelWord >> 8u) & 255u),
		float((texelWord >> 16u) & 255u), float(texelWord >> 24u)) / 255.0;
	if (_srgb) { color.rgb = toLinearAccurate(color.rgb); }
	return color;
}
vec4 rayTextureLevel(uint _offset, ivec2 _size, vec2 _uv, uint _flags, bool _srgb)
{
	vec2 uv = vec2(rayAlphaCoordinate(_uv.x, _flags, 1u, 4u),
		rayAlphaCoordinate(_uv.y, _flags, 2u, 8u));
	vec2 pixel = uv * vec2(_size);
	if ((_flags & 16u) != 0u)
	{
		return rayTexel(_offset, ivec2(floor(pixel)), _size, _flags, _srgb);
	}
	vec2 top = floor(pixel - 0.5), blend = pixel - 0.5 - top;
	ivec2 p = ivec2(top);
	return mix(mix(rayTexel(_offset, p, _size, _flags, _srgb),
			rayTexel(_offset, p + ivec2(1, 0), _size, _flags, _srgb), blend.x),
		mix(rayTexel(_offset, p + ivec2(0, 1), _size, _flags, _srgb),
			rayTexel(_offset, p + ivec2(1, 1), _size, _flags, _srgb), blend.x), blend.y);
}
vec4 rayMaterialTexture(uint _material, uint _map, vec2 _uv, float _footprint)
{
	uint image = _material + 12u + _map * 4u, offset = rayUint(image);
	if (offset == 0xffffffffu) { return vec4_splat(1.0); }
	ivec2 size = ivec2(int(rayUint(image + 1u)), int(rayUint(image + 2u)));
	uint options = rayUint(image + 3u), flags = options >> 16u;
	int levels = int(options & 255u);
	float lod = clamp(log2(max(1.0, _footprint * float(max(size.x, size.y)))),
		0.0, float(max(0, levels - 1)));
	int level = int(floor(lod));
	for (int mip = 0; mip < level; ++mip)
	{
		offset += uint(size.x * size.y);
		size = max(size / 2, ivec2(1, 1));
	}
	vec4 a = rayTextureLevel(offset, size, _uv, flags, (options & 256u) != 0u);
	if (level + 1 >= levels || (flags & 16u) != 0u) { return a; }
	vec4 b = rayTextureLevel(offset + uint(size.x * size.y), max(size / 2, ivec2(1, 1)),
		_uv, flags, (options & 256u) != 0u);
	return mix(a, b, fract(lod));
}

#endif // FROST_RAY_SCENE_SH
