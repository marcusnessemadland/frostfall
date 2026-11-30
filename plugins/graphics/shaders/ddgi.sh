/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef FROST_DDGI_SH
#define FROST_DDGI_SH

// Ray-traced irradiance fields, McGuire, GDC 2019. Atlas tiles include a
// mirrored octahedral border: 6x6 irradiance and 16x16 distance moments.
SAMPLER2D(s_giIrradiance, 8);
SAMPLER2D(s_giDistance, 9);
SAMPLER2D(s_giData, 10);
uniform vec4 u_giGrid;
uniform vec4 u_giOrigins[4];
uniform vec4 u_giPrevious[4];
uniform vec4 u_giParameters[3];
uniform vec4 u_giSky;
uniform vec4 u_giAtlas; // Probes per ray-data row, ray texture width and height.
uniform vec4 u_giCenters[2]; // Current/previous camera position and cascade transition width.

#define GI_PI 3.14159265359
#define GI_RAYS int(u_giParameters[0].x)
#define GI_HISTORY (u_giParameters[0].w > 0.5)

ivec3 giCounts() { return ivec3(u_giGrid.xyz); }
vec2 giAtlasSize() { return vec2(u_giGrid.x * u_giGrid.z, u_giGrid.y * u_giGrid.w); }
ivec3 giModulo(ivec3 _value, ivec3 _size) { return (_value % _size + _size) % _size; }
vec4 giOrigin(int _cascade, bool _previous)
{
	return _previous ? u_giPrevious[_cascade] : u_giOrigins[_cascade];
}
ivec2 giSlot(ivec3 _cell, int _cascade)
{
	ivec3 cell = giModulo(_cell, giCounts());
	return ivec2(cell.x + cell.z * int(u_giGrid.x), cell.y + _cascade * int(u_giGrid.y));
}
ivec3 giCell(ivec2 _slot)
{
	int cascade = _slot.y / int(u_giGrid.y);
	vec4 origin = u_giOrigins[cascade];
	ivec3 first = ivec3(floor(origin.xyz / origin.w + 0.5));
	ivec3 cell = ivec3(_slot.x % int(u_giGrid.x), _slot.y % int(u_giGrid.y),
		_slot.x / int(u_giGrid.x));
	return first + giModulo(cell - first, giCounts());
}
vec3 giPosition(ivec2 _slot)
{
	return vec3(giCell(_slot)) * u_giOrigins[_slot.y / int(u_giGrid.y)].w;
}
ivec2 giRayPixel(int _ray, int _probe)
{
	int columns = int(u_giAtlas.x);
	return ivec2((_probe % columns) * GI_RAYS + _ray, _probe / columns);
}
vec2 giOctEncode(vec3 _direction)
{
	vec3 p = _direction / max(dot(abs(_direction), vec3_splat(1.0)), 1e-8);
	vec2 signP = vec2(p.x >= 0.0 ? 1.0 : -1.0, p.y >= 0.0 ? 1.0 : -1.0);
	return (p.z >= 0.0 ? p.xy : (1.0 - abs(p.yx)) * signP) * 0.5 + 0.5;
}
vec3 giOctDecode(vec2 _uv)
{
	vec2 p = _uv * 2.0 - 1.0;
	vec3 n = vec3(p, 1.0 - abs(p.x) - abs(p.y));
	float t = max(-n.z, 0.0);
	n.xy += vec2(n.x >= 0.0 ? -t : t, n.y >= 0.0 ? -t : t);
	return normalize(n);
}
vec3 giTexelDirection(ivec2 _pixel, int _interior)
{
	ivec2 p = _pixel;
	if (p.x == 0) { p = ivec2(1, _interior + 1 - p.y); }
	else if (p.x == _interior + 1) { p = ivec2(_interior, _interior + 1 - p.y); }
	if (p.y == 0) { p = ivec2(_interior + 1 - p.x, 1); }
	else if (p.y == _interior + 1) { p = ivec2(_interior + 1 - p.x, _interior); }
	return giOctDecode((vec2(p) - 0.5) / float(_interior));
}
vec2 giUv(ivec2 _slot, vec3 _direction, float _interior)
{
	return (vec2(_slot) * (_interior + 2.0) + 1.0 + giOctEncode(_direction) * _interior)
		/ (giAtlasSize() * (_interior + 2.0));
}
vec4 giProbe(ivec2 _slot)
{
	return texture2DLod(s_giData, (vec2(_slot) + 0.5) / giAtlasSize(), 0.0);
}
vec3 giRayDirection(int _ray, int _count, ivec3 _cell)
{
	// No frame-dependent rotation: a stationary scene has identical quadrature every frame.
	// Integer world-cell hashing survives scrolling, including non-integral probe spacing.
	uvec3 cell = uvec3(_cell);
	uint hash = cell.x * 73856093u ^ cell.y * 19349663u ^ cell.z * 83492791u;
	hash ^= hash >> 16u; hash *= 2246822519u; hash ^= hash >> 13u;
	float phase = float(hash & 0x00ffffffu) / 16777216.0;
	float y = 1.0 - 2.0 * (float(_ray) + 0.5) / float(_count);
	float r = sqrt(max(0.0, 1.0 - y * y));
	float angle = 2.0 * GI_PI * fract(float(_ray) * 0.61803398875 + phase);
	return vec3(cos(angle) * r, y, sin(angle) * r);
}
bool giRetained(vec3 _position, int _cascade)
{
	vec4 previous = u_giPrevious[_cascade];
	vec3 end = previous.xyz + (u_giGrid.xyz - 1.0) * previous.w;
	return GI_HISTORY && all(greaterThanEqual(_position, previous.xyz - 0.001)) &&
		all(lessThanEqual(_position, end + 0.001));
}
vec3 giSampleCascade(vec3 _position, vec3 _normal, vec3 _view, int _cascade, bool _previous)
{
	vec4 origin = giOrigin(_cascade, _previous);
	vec3 biased = _position + _normal * u_giParameters[1].x + _view * u_giParameters[1].y;
	// Extrapolate using the closest boundary cell, including its visibility query.
	vec3 q = clamp(biased, origin.xyz, origin.xyz + (u_giGrid.xyz - 1.0) * origin.w);
	vec3 coordinate = (q - origin.xyz) / origin.w;
	ivec3 base = min(ivec3(floor(coordinate)), giCounts() - 2);
	vec3 alpha = saturate(coordinate - vec3(base));
	ivec3 first = ivec3(floor(origin.xyz / origin.w + 0.5));
	vec3 irradiance = vec3_splat(0.0);
	float weights = 0.0;
	for (int corner = 0; corner < 8; ++corner)
	{
		ivec3 offset = ivec3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1);
		ivec2 slot = giSlot(first + base + offset, _cascade);
		vec4 probe = giProbe(slot);
		if (probe.w < 0.5) { continue; }
		vec3 delta = probe.xyz - q;
		float distance = length(delta);
		vec3 direction = distance > 1e-6 ? delta / distance : _normal;
		vec3 trilinear = mix(1.0 - alpha, alpha, vec3(offset));
		float facing = dot(direction, _normal) * 0.5 + 0.5;
		float weight = facing * facing + 0.2;
		vec2 moments = texture2DLod(s_giDistance, giUv(slot, -direction, 16.0), 0.0).rg;
		float r = max(0.0, distance / (origin.w * 2.0) - 0.005);
		if (r > moments.x)
		{
			float variance = max(0.0, moments.y - moments.x * moments.x);
			float difference = r - moments.x;
			float visibility = variance / max(variance + difference * difference, 1e-8);
			weight *= visibility * visibility * visibility;
		}
		if (weight < 0.2) { weight *= weight * weight / 0.04; }
		weight *= trilinear.x * trilinear.y * trilinear.z;
		vec4 sampleValue = texture2DLod(s_giIrradiance, giUv(slot, _normal, 6.0), 0.0);
		weight *= sampleValue.a;
		irradiance += sampleValue.rgb * weight;
		weights += weight;
	}
	// Never fall back to unoccluded weights when all neighboring probes are hidden.
	irradiance /= max(weights, 0.0001);
	return irradiance * irradiance;
}
vec3 giSample(vec3 _position, vec3 _normal, vec3 _view, bool _previous)
{
	if (_previous && !GI_HISTORY) { return vec3_splat(0.0); }
	vec3 irradiance = vec3_splat(0.0);
	float remaining = 1.0;
	vec4 center = u_giCenters[_previous ? 1 : 0];
	for (int cascade = 0; cascade < int(u_giGrid.w); ++cascade)
	{
		vec4 origin = giOrigin(cascade, _previous);
		// The lattice scrolls in whole cells; its blending region moves continuously.
		vec3 extent = max((u_giGrid.xyz - 4.0) * 0.5, vec3_splat(1.0));
		vec3 margin = extent - abs((_position - center.xyz) / origin.w);
		float transition = min(center.w, min(extent.x, min(extent.y, extent.z)) * 0.5);
		float weight = cascade + 1 == int(u_giGrid.w) ? 1.0
			: smoothstep(0.0, transition, min(margin.x, min(margin.y, margin.z)));
		if (weight > 0.0 && remaining > 0.001)
		{
			irradiance += giSampleCascade(_position, _normal, _view, cascade, _previous)
				* weight * remaining;
		}
		remaining *= 1.0 - weight;
	}
	return irradiance;
}

#endif // FROST_DDGI_SH
