/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef FROST_DDGI_SH
#define FROST_DDGI_SH

// Ray-traced irradiance fields, McGuire, GDC 2019. Atlas tiles include a
// mirrored octahedral border: 6x6 irradiance and 16x16 distance moments.
SAMPLER2D(s_giIrradiance, 8);
SAMPLER2D(s_giSkyIrradiance, 6);
SAMPLER2D(s_giDistance, 9);
SAMPLER2D(s_giData, 10);
uniform vec4 u_giGrid;
uniform mat4 u_giWorld; // Probe grid coordinates to world space.
uniform mat4 u_giInverse;
uniform vec4 u_giSpacing; // World-space cell lengths and distance normalization.
uniform vec4 u_giParameters[2];
uniform vec4 u_giSky;
uniform vec4 u_giAtlas; // Probe atlas width/height and ray texture width/height.

#define GI_PI 3.14159265359
#define GI_RAYS int(u_giParameters[0].x)
#define GI_HISTORY (u_giParameters[0].w > 0.5)

ivec3 giCounts() { return ivec3(u_giGrid.xyz); }
vec2 giAtlasSize() { return u_giAtlas.xy; }
int giIndex(ivec2 _slot) { return _slot.y * int(u_giAtlas.x) + _slot.x; }
ivec2 giSlot(ivec3 _cell)
{
	int index = _cell.x + int(u_giGrid.x) * (_cell.y + int(u_giGrid.y) * _cell.z);
	int row = index / int(u_giAtlas.x);
	return ivec2(index - row * int(u_giAtlas.x), row);
}
ivec3 giCell(ivec2 _slot)
{
	int index = giIndex(_slot), x = index % int(u_giGrid.x);
	index /= int(u_giGrid.x);
	return ivec3(x, index % int(u_giGrid.y), index / int(u_giGrid.y));
}
vec3 giPosition(ivec2 _slot) { return mul(u_giWorld, vec4(vec3(giCell(_slot)), 1.0)).xyz; }
ivec2 giRayPixel(int _ray, int _probe)
{
	int columns = int(u_giAtlas.z) / GI_RAYS;
	int row = _probe / columns;
	return ivec2((_probe - row * columns) * GI_RAYS + _ray, row);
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
	// Each fixed grid cell has the same ray distribution every frame.
	uvec3 cell = uvec3(_cell);
	uint hash = cell.x * 73856093u ^ cell.y * 19349663u ^ cell.z * 83492791u;
	hash ^= hash >> 16u; hash *= 2246822519u; hash ^= hash >> 13u;
	float phase = float(hash & 0x00ffffffu) / 16777216.0;
	float y = 1.0 - 2.0 * (float(_ray) + 0.5) / float(_count);
	float r = sqrt(max(0.0, 1.0 - y * y));
	float angle = 2.0 * GI_PI * fract(float(_ray) * 0.61803398875 + phase);
	return vec3(cos(angle) * r, y, sin(angle) * r);
}
void giSampleLighting(vec3 _position, vec3 _normal, vec3 _view, out vec3 _sky, out vec3 _indirect)
{
	vec3 biased = _position + _normal * u_giParameters[1].x + _view * u_giParameters[1].y;
	// Geometry outside the volume uses its closest boundary cell.
	vec3 coordinate = clamp(mul(u_giInverse, vec4(biased, 1.0)).xyz,
		vec3_splat(0.0), u_giGrid.xyz - 1.0);
	vec3 q = mul(u_giWorld, vec4(coordinate, 1.0)).xyz;
	ivec3 base = min(ivec3(floor(coordinate)), giCounts() - 2);
	vec3 alpha = saturate(coordinate - vec3(base));
	vec3 irradiance = vec3_splat(0.0), sky = vec3_splat(0.0);
	float weights = 0.0;
	for (int corner = 0; corner < 8; ++corner)
	{
		ivec3 offset = ivec3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1);
		ivec2 slot = giSlot(base + offset);
		vec4 probe = giProbe(slot);
		if (probe.w < 0.5) { continue; }
		vec3 delta = probe.xyz - q;
		float distance = length(delta);
		vec3 direction = distance > 1e-6 ? delta / distance : _normal;
		vec3 trilinear = max(vec3_splat(0.001), mix(1.0 - alpha, alpha, vec3(offset)));
		vec3 unbiased = probe.xyz - _position;
		float facing = dot(unbiased / max(length(unbiased), 1e-6), _normal) * 0.5 + 0.5;
		float weight = facing * facing + 0.2;
		vec2 moments = texture2DLod(s_giDistance, giUv(slot, -direction, 16.0), 0.0).rg;
		float r = max(0.0, distance / u_giSpacing.w);
		if (r > moments.x)
		{
			float variance = abs(moments.y - moments.x * moments.x);
			float difference = r - moments.x;
			float visibility = variance / max(variance + difference * difference, 1e-8);
			weight *= visibility * visibility * visibility;
		}
		if (weight < 0.2) { weight *= weight * weight / 0.04; }
		weight *= trilinear.x * trilinear.y * trilinear.z;
		vec4 sampleValue = texture2DLod(s_giIrradiance, giUv(slot, _normal, 6.0), 0.0);
		weight *= sampleValue.a;
		irradiance += sampleValue.rgb * weight;
		sky += texture2DLod(s_giSkyIrradiance, giUv(slot, _normal, 6.0), 0.0).rgb * weight;
		weights += weight;
	}
	if (weights == 0.0) { _sky = _indirect = vec3_splat(0.0); return; }
	irradiance /= weights; sky /= weights;
	_sky = sky * sky; _indirect = irradiance * irradiance;
}

vec3 giSample(vec3 _position, vec3 _normal, vec3 _view)
{
	vec3 sky, indirect;
	giSampleLighting(_position, _normal, _view, sky, indirect);
	return sky + indirect;
}

#endif // FROST_DDGI_SH
