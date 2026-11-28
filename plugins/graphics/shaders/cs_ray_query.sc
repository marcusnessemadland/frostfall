/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include "../common/common.sh"
#include "ray_scene.sh"

BUFFER_RAW_RO(b_rays, 1);
BUFFER_RAW_WO(b_rayHits, 2);
uniform vec4 u_rayParameters;

NUM_THREADS(64, 1, 1)
void main()
{
	uint index = gl_GlobalInvocationID.x + gl_GlobalInvocationID.y * uint(u_rayParameters.z);
	if (index >= (uint(u_rayParameters.x) | (uint(u_rayParameters.y) << 16u))) { return; }
	uint ray = index * 12u;
	vec3 origin = vec3(
		rawLoadFloat(b_rays, ray), rawLoadFloat(b_rays, ray + 1u), rawLoadFloat(b_rays, ray + 2u));
	vec3 direction = vec3(rawLoadFloat(b_rays, ray + 4u), rawLoadFloat(b_rays, ray + 5u),
		rawLoadFloat(b_rays, ray + 6u));
	RayHit hit =
		traceRay(origin, direction, rawLoadFloat(b_rays, ray + 3u), rawLoadFloat(b_rays, ray + 7u),
			rawLoadUint(b_rays, ray + 8u), rawLoadUint(b_rays, ray + 9u));
	uint result = index * 16u;
	rawStoreUint(b_rayHits, result, hit.ids.x);
	rawStoreUint(b_rayHits, result + 1u, hit.ids.y);
	rawStoreUint(b_rayHits, result + 2u, hit.ids.z);
	rawStoreUint(b_rayHits, result + 3u, hit.ids.w);
	rawStoreFloat(b_rayHits, result + 4u, hit.distance.x);
	rawStoreFloat(b_rayHits, result + 5u, hit.distance.y);
	rawStoreFloat(b_rayHits, result + 6u, hit.distance.z);
	rawStoreUint(b_rayHits, result + 7u, hit.material);
	rawStoreFloat(b_rayHits, result + 8u, hit.normal.x);
	rawStoreFloat(b_rayHits, result + 9u, hit.normal.y);
	rawStoreFloat(b_rayHits, result + 10u, hit.normal.z);
	rawStoreUint(b_rayHits, result + 11u, 0u);
	rawStoreFloat(b_rayHits, result + 12u, hit.uv.x);
	rawStoreFloat(b_rayHits, result + 13u, hit.uv.y);
	rawStoreUint(b_rayHits, result + 14u, 0u);
	rawStoreUint(b_rayHits, result + 15u, 0u);
}
