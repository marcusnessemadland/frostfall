/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "../common/common.sh"
#include <bgfx_compute.sh>
#include "surface.sh"
BUFFER_RO(b_debugLights, vec4, 1);
IMAGE2D_WO(s_debugBudgetOutput, rgba32f, 2);
uniform vec4 u_debugView[4];
uniform mat4 u_sceneView;
SHARED vec2 s_cost[256];
NUM_THREADS(16, 16, 1)
void main()
{
	int lane = int(gl_LocalInvocationID.x + gl_LocalInvocationID.y * 16u);
	vec2 maximum = vec2_splat(0.0);
	for (int yy = 0; yy < 2; ++yy) for (int xx = 0; xx < 2; ++xx)
	{
		vec2 pixel = vec2(gl_WorkGroupID.xy) * 32.0 + vec2(gl_LocalInvocationID.xy) + vec2(float(xx), float(yy)) * 16.0;
		if (any(greaterThanEqual(pixel, u_debugView[0].yz))) { continue; }
		vec2 uv = (pixel + 0.5) / u_debugView[0].yz;
		if (texture2DLod(s_normal, uv, 0.0).a < 0.5)
		{
			if (u_debugView[0].x > 12.5) { imageStore(s_debugBudgetOutput, ivec2(pixel), vec4_splat(0.0)); }
			continue;
		}
		vec3 position = surfacePosition(uv);
		float lights = b_debugLights[0].x, shadows = 0.0;
		float depth = mul(u_sceneView, vec4(position, 1.0)).z;
		if (b_debugLights[0].y > 0.0 && depth <= u_debugView[3].x)
		{
			shadows = b_debugLights[0].y;
			int cascade = depth < u_debugView[3].y ? 0 : (depth < u_debugView[3].z ? 1 : (depth < u_debugView[3].w ? 2 : 3));
			float nearSplit = cascade == 0 ? 0.0 : (cascade == 1 ? u_debugView[3].y : u_debugView[3].z);
			float farSplit = cascade == 0 ? u_debugView[3].y : (cascade == 1 ? u_debugView[3].z : u_debugView[3].w);
			if (cascade < 3 && depth > farSplit - max((farSplit - nearSplit) * b_debugLights[0].w, 0.0001)) { shadows += b_debugLights[0].y; }
		}
		for (int light = 0; light < int(b_debugLights[0].z); ++light)
		{
			vec4 positionRange = b_debugLights[1 + light * 3];
			vec4 directionCone = b_debugLights[2 + light * 3], cost = b_debugLights[3 + light * 3];
			vec3 delta = position - positionRange.xyz;
			if (dot(delta, delta) >= positionRange.w * positionRange.w) { continue; }
			if (cost.x > 0.5 && cost.x < 1.5 && dot(delta * inversesqrt(max(dot(delta, delta), 0.00000001)), directionCone.xyz) <= directionCone.w) { continue; }
			if (cost.x > 1.5 && cost.z < 0.5 && dot(delta, directionCone.xyz) <= 0.0) { continue; }
			lights += 1.0; shadows += cost.y;
		}
		maximum = max(maximum, vec2(lights, shadows));
		if (u_debugView[0].x > 12.5) { imageStore(s_debugBudgetOutput, ivec2(pixel), vec4(lights, shadows, 0.0, 1.0)); }
	}
	if (u_debugView[0].x > 12.5) { return; }
	s_cost[lane] = maximum;
	barrier();
	for (int offset = 128; offset > 0; offset /= 2)
	{
		if (lane < offset) { s_cost[lane] = max(s_cost[lane], s_cost[lane + offset]); }
		barrier();
	}
	if (lane == 0) { imageStore(s_debugBudgetOutput, ivec2(gl_WorkGroupID.xy), vec4(s_cost[0], 0.0, 1.0)); }
}
