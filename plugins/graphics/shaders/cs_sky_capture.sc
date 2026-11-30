/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include <bgfx_compute.sh>
#include "atmosphere_render.sh"

IMAGE2D_ARRAY_WO(s_skyOutput, rgba16f, 3);
IMAGE2D_ARRAY_WO(s_skyDiffuseOutput, rgba16f, 4);
uniform vec4 u_skyCapture; // Face size, sky available.

vec3 skyDirection(vec2 _uv, int _face)
{
	if (_face == 0) { return vec3( 1.0, -_uv.y, -_uv.x); }
	if (_face == 1) { return vec3(-1.0, -_uv.y,  _uv.x); }
	if (_face == 2) { return vec3( _uv.x,  1.0,  _uv.y); }
	if (_face == 3) { return vec3( _uv.x, -1.0, -_uv.y); }
	if (_face == 4) { return vec3( _uv.x, -_uv.y,  1.0); }
	return vec3(-_uv.x, -_uv.y, -1.0);
}

NUM_THREADS(8, 8, 1)
void main()
{
	ivec3 pixel = ivec3(gl_GlobalInvocationID);
	if (pixel.x >= int(u_skyCapture.x) || pixel.y >= int(u_skyCapture.x)) { return; }
	vec2 uv = (vec2(pixel.xy) + 0.5) * (2.0 / u_skyCapture.x) - 1.0;
	vec3 radiance = vec3_splat(0.0);
	vec3 diffuseRadiance = vec3_splat(0.0);
	if (u_skyCapture.y > 0.5)
	{
		// The directional light supplies the sun separately, including at ray hits.
		vec3 direction = normalize(skyDirection(uv, pixel.z));
		radiance = evaluateAtmosphere(direction);
		diffuseRadiance = evaluateAtmosphere(direction, false);
	}
	imageStore(s_skyOutput, pixel, vec4(radiance, 1.0));
	imageStore(s_skyDiffuseOutput, pixel, vec4(diffuseRadiance, 1.0));
}
