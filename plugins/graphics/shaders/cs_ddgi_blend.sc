/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "../common/common.sh"
#include <bgfx_compute.sh>
#include "ddgi.sh"

SAMPLER2D(s_giRayData, 0);
SAMPLER2D(s_giCurrentData, 11);
IMAGE2D_WO(s_giIrradianceOutput, rgba16f, 1);
IMAGE2D_WO(s_giDistanceOutput, rgba32f, 2);
SHARED vec4 s_giSamples[512];
SHARED vec4 s_giDirections[512];

NUM_THREADS(8, 8, 1)
void main()
{
	ivec2 slot = ivec2(gl_WorkGroupID.xy);
	int lane = int(gl_LocalInvocationID.x + gl_LocalInvocationID.y * 8u);
	int index = slot.y * int(giAtlasSize().x) + slot.x;
	vec3 nominal = giPosition(slot);
	for (int ray = lane; ray < GI_RAYS; ray += 64)
	{
		s_giSamples[ray] = texture2DLod(s_giRayData,
			(vec2(giRayPixel(ray, index)) + 0.5) / u_giAtlas.yz, 0.0);
		s_giDirections[ray] = vec4(giRayDirection(ray, GI_RAYS, giCell(slot)), 0.0);
	}
	barrier();
	vec4 probe = texture2DLod(s_giCurrentData, (vec2(slot) + 0.5) / giAtlasSize(), 0.0);
	int cascade = slot.y / int(u_giGrid.y), backfaces = 0;
	for (int ray = 0; ray < GI_RAYS; ++ray)
	{
		if (s_giSamples[ray].w < 0.0) { ++backfaces; }
	}
	bool valid = probe.w > 0.5 && backfaces * 4 <= GI_RAYS;
	bool retained = false;
	if (giRetained(nominal, cascade))
	{
		vec4 previous = giProbe(slot);
		retained = previous.w > 0.5 && length(previous.xyz - probe.xyz) < 0.001;
	}
	float hysteresis = retained ? u_giParameters[0].z : 0.0;
	for (int pixel = lane; pixel < 64; pixel += 64)
	{
		ivec2 local = ivec2(pixel % 8, pixel / 8);
		vec3 direction = giTexelDirection(local, 6);
		vec3 radiance = vec3_splat(0.0);
		float weights = 0.0;
		for (int ray = 0; ray < GI_RAYS; ++ray)
		{
			float weight = max(0.0, dot(direction, s_giDirections[ray].xyz));
			radiance += s_giSamples[ray].rgb * weight;
			weights += weight;
		}
		vec3 encoded = sqrt(max(vec3_splat(0.0), radiance * (GI_PI / max(weights, 1e-8))));
		vec4 previous = vec4_splat(0.0);
		if (retained)
		{
			previous = texture2DLod(s_giIrradiance,
				(vec2(slot * 8 + local) + 0.5) / (giAtlasSize() * 8.0), 0.0);
		}
		float history = previous.a > 0.5 ? hysteresis : 0.0;
		if (dot(radiance, vec3_splat(1.0)) == 0.0) { history = 0.0; }
		float change = length(encoded - previous.rgb);
		if (change > max(0.05, length(previous.rgb) * 0.2)) { history = min(history, 0.8); }
		vec3 result = valid ? mix(encoded, previous.rgb, history) : vec3_splat(0.0);
		imageStore(s_giIrradianceOutput, slot * 8 + local, vec4(result, valid ? 1.0 : 0.0));
	}
	float spacing = u_giOrigins[cascade].w;
	for (int pixel = lane; pixel < 324; pixel += 64)
	{
		ivec2 local = ivec2(pixel % 18, pixel / 18);
		vec3 direction = giTexelDirection(local, 16);
		vec2 moments = vec2_splat(0.0);
		float weights = 0.0;
		for (int ray = 0; ray < GI_RAYS; ++ray)
		{
			float weight = pow(max(0.0, dot(direction, s_giDirections[ray].xyz)), 50.0);
			float distance = abs(s_giSamples[ray].w);
			if (s_giSamples[ray].w < 0.0) { distance *= 0.2; }
			distance = min(1.0, distance / (spacing * 2.0));
			moments += vec2(distance, distance * distance) * weight;
			weights += weight;
		}
		moments /= max(weights, 1e-12);
		if (retained && valid)
		{
			vec2 previous = texture2DLod(s_giDistance,
				(vec2(slot * 18 + local) + 0.5) / (giAtlasSize() * 18.0), 0.0).rg;
			// Newly introduced occluders must block immediately, without stale visibility.
			float history = moments.x < previous.x - 0.005 ? 0.0 : min(hysteresis, 0.9);
			moments = mix(moments, previous, history);
		}
		imageStore(s_giDistanceOutput, slot * 18 + local,
			vec4(moments, 0.0, valid ? 1.0 : 0.0));
	}
}
