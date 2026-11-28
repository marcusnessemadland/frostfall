/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include <bgfx_compute.sh>
#include "atmosphere_render.sh"

IMAGE2D_WO(s_atmosphereOutput, rgba16f, 3);

NUM_THREADS(8, 8, 1)
void main()
{
	ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
	if (pixel.x >= 192 || pixel.y >= 108) { return; }
	float radius = min(u_atmosphereView.w, ATMO_TOP - 0.001);
	float viewCos, azimuthCos;
	atmosphereSkyParams((vec2(pixel) + 0.5) / vec2(192.0, 108.0), radius, viewCos, azimuthCos);
	float sunCos = dot(normalize(u_atmosphereView.xyz), u_atmosphereSun.xyz);
	vec3 sun = vec3(sqrt(max(0.0, 1.0 - sunCos * sunCos)), 0.0, sunCos);
	float viewSin = sqrt(max(0.0, 1.0 - viewCos * viewCos));
	vec3 direction = vec3(viewSin * azimuthCos, viewSin * sqrt(max(0.0, 1.0 - azimuthCos * azimuthCos)), viewCos);
	vec3 luminance = integrateAtmosphere(vec3(0.0, 0.0, radius), direction, sun);
	imageStore(s_atmosphereOutput, pixel, vec4(luminance, 1.0));
}
