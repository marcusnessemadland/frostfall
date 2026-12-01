/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "../common/common.sh"
#include "ray_scene.sh"
#include "ddgi.sh"

IMAGE2D_WO(s_giOutput, rgba32f, 1);

SHARED vec4 s_giGuideHits[32];
SHARED vec4 s_giPosition;
SHARED uint s_giContinue;

NUM_THREADS(32, 1, 1)
void main()
{
	ivec2 slot = ivec2(gl_WorkGroupID.xy);
	int lane = int(gl_LocalInvocationID.x);
	vec3 nominal = giPosition(slot);
	if (giIndex(slot) >= int(u_giGrid.w))
	{
		if (lane == 0) { imageStore(s_giOutput, slot, vec4(nominal, 0.0)); }
		return;
	}
	float spacing = min(u_giSpacing.x, min(u_giSpacing.y, u_giSpacing.z));
	float reach = length(u_giSpacing.xyz);
	float clearance = max(0.01, spacing * 0.08);
	vec3 direction;
	if (lane < 6)
	{
		direction = lane < 2 ? vec3(1.0, 0.0, 0.0)
			: (lane < 4 ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0));
		direction *= (lane & 1) == 0 ? 1.0 : -1.0;
	}
	else { direction = giRayDirection(lane - 6, 26, giCell(slot)); }
	if (lane == 0)
	{
		s_giPosition = vec4(nominal, 0.0);
		s_giContinue = 1u;
	}
	barrier();
	// Recompute from the lattice each frame. Relocation has no update interval,
	// persistent solver state, or camera dependence.
	LOOP for (int iteration = 0; iteration < 4; ++iteration)
	{
		if (s_giContinue != 0u)
		{
			RayHit hit = traceRay(s_giPosition.xyz, direction, 0.0, reach, 1u, 4u);
			float distance = hit.ids.x == 0xffffffffu ? reach * 2.0 : hit.distance.x;
			// Raster sidedness does not turn a closed solid into an interior light receiver.
			if (!hit.frontFace) { distance = -max(0.001, distance); }
			s_giGuideHits[lane] = vec4(direction, distance);
		}
		barrier();
		if (lane == 0 && s_giContinue != 0u)
		{
			float nearestBack = spacing, nearestFront = clearance;
			vec3 escape = vec3_splat(0.0), push = vec3_splat(0.0);
			int backfaces = 0;
			LOOP for (int ray = 0; ray < 32; ++ray)
			{
				vec4 hit = s_giGuideHits[ray];
				if (hit.w < 0.0)
				{
					++backfaces;
					if (-hit.w < nearestBack)
					{
						nearestBack = -hit.w;
						escape = hit.xyz * (nearestBack + clearance);
					}
				}
				else if (hit.w < nearestFront)
				{
					nearestFront = hit.w;
					push = -hit.xyz * (clearance - nearestFront);
				}
			}
			bool valid = backfaces <= 8;
			// Open air still receives sky lighting. Only geometric backfaces invalidate probes.
			s_giPosition.w = valid ? 1.0 : 0.0;
			vec3 movement = valid ? push : escape;
			vec3 candidate = s_giPosition.xyz + movement;
			if (length(movement) < 0.001 || length(candidate - nominal) > spacing * 0.45 ||
				iteration + 1 == 4)
			{
				s_giContinue = 0u;
			}
			else { s_giPosition.xyz = candidate; }
		}
		barrier();
	}
	if (lane == 0) { imageStore(s_giOutput, slot, s_giPosition); }
}
