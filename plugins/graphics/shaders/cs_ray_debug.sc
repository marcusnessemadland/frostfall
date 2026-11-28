/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include "../common/common.sh"
#include "ray_scene.sh"

IMAGE2D_WO(s_rayOutput, rgba8, 1);
uniform vec4 u_rayParameters;
uniform mat4 u_rayInverseViewProjection;

NUM_THREADS(8, 8, 1)
void main()
{
	ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
	if (pixel.x >= int(u_rayParameters.x) || pixel.y >= int(u_rayParameters.y)) { return; }
	vec2 uv = (vec2(pixel) + 0.5) / u_rayParameters.xy;
	if (u_rayParameters.w > 0.5) { uv.y = 1.0 - uv.y; }
	vec2 ndc = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
	vec4 nearPosition = mul(u_rayInverseViewProjection, vec4(ndc, u_rayParameters.z, 1.0));
	vec4 farPosition = mul(u_rayInverseViewProjection, vec4(ndc, 1.0, 1.0));
	vec3 origin = nearPosition.xyz / nearPosition.w, end = farPosition.xyz / farPosition.w;
	vec3 direction = normalize(end - origin);
	RayHit hit = traceRay(origin, direction, 0.001, length(end - origin), 1u, 2u);
	vec3 color = hit.ids.x == 0xffffffffu ? vec3_splat(0.0) : hit.normal * 0.5 + 0.5;
	imageStore(s_rayOutput, pixel, vec4(color, 1.0));
}
