/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "../common/common.sh"
#include <bgfx_compute.sh>
#include "ddgi.sh"

SAMPLER2D(s_giRayData, 0);
SAMPLER2D(s_giCurrentData, 11);
#define COMP_rg32f float2
IMAGE2D_WO(s_giIrradianceOutput, rgba16f, 1);
IMAGE2D_WO(s_giDistanceOutput, rg32f, 2);
IMAGE2D_WO(s_giSkyOutput, rgba16f, 3);
SHARED vec4 s_giSamples[512];
SHARED vec4 s_giDirections[512];

vec3 blendIrradiance(vec3 _encoded, vec4 _previous, float _hysteresis)
{
	float history = _previous.a > 0.5 ? _hysteresis : 0.0;
	if (dot(_encoded, vec3_splat(1.0)) == 0.0) { history = 0.0; }
	if (length(_encoded - _previous.rgb) > max(0.05, length(_previous.rgb) * 0.2)) { history = min(history, 0.8); }
	return mix(_encoded, _previous.rgb, history);
}

NUM_THREADS(8, 8, 1)
void main()
{
	ivec2 slot = ivec2(gl_WorkGroupID.xy);
	int lane = int(gl_LocalInvocationID.x + gl_LocalInvocationID.y * 8u);
	int index = giIndex(slot);
	vec4 probe = texture2DLod(s_giCurrentData, (vec2(slot) + 0.5) / giAtlasSize(), 0.0);
	if (probe.w < 0.5)
	{
		imageStore(s_giIrradianceOutput, slot * 8 + ivec2(lane % 8, lane / 8), vec4_splat(0.0));
		imageStore(s_giSkyOutput, slot * 8 + ivec2(lane % 8, lane / 8), vec4_splat(0.0));
		for (int pixel = lane; pixel < 324; pixel += 64)
		{ imageStore(s_giDistanceOutput, slot * 18 + ivec2(pixel % 18, pixel / 18), vec4_splat(0.0)); }
		return;
	}
	for (int ray = lane; ray < GI_RAYS; ray += 64)
	{
		s_giSamples[ray] = texture2DLod(s_giRayData,
			(vec2(giRayPixel(ray, index)) + 0.5) / u_giAtlas.zw, 0.0);
		s_giDirections[ray] = vec4(giRayDirection(ray, GI_RAYS, giCell(slot)), 0.0);
	}
	barrier();
	int backfaces = 0;
	float reach = length(u_giSpacing.xyz) * 1.5;
	for (int ray = 0; ray < GI_RAYS; ++ray)
	{
		float distance = s_giSamples[ray].w;
		if (distance < 0.0 && -distance <= reach) { ++backfaces; }
	}
	// Confirm local occupancy with the radiance rays. Distant backfaces cannot
	// place this probe inside a solid; they are only excluded from radiance blending.
	bool valid = backfaces < max(1, GI_RAYS / 10);
	bool retained = false;
	if (GI_HISTORY)
	{
		vec4 previous = giProbe(slot);
		retained = previous.w > 0.5 && length(previous.xyz - probe.xyz) < 0.001;
	}
	float hysteresis = retained ? u_giParameters[0].z : 0.0;
	for (int pixel = lane; pixel < 64; pixel += 64)
	{
		ivec2 local = ivec2(pixel % 8, pixel / 8);
		vec3 direction = giTexelDirection(local, 6);
		vec3 radiance = vec3_splat(0.0), skyRadiance = vec3_splat(0.0);
		float weights = 0.0;
		for (int ray = 0; ray < GI_RAYS; ++ray)
		{
			if (s_giSamples[ray].w < 0.0) { continue; }
			float weight = max(0.0, dot(direction, s_giDirections[ray].xyz));
			if (s_giSamples[ray].w > u_giParameters[0].y) { skyRadiance += s_giSamples[ray].rgb * weight; }
			else { radiance += s_giSamples[ray].rgb * weight; }
			weights += weight;
		}
		vec3 encoded = sqrt(max(vec3_splat(0.0), radiance * (GI_PI / max(weights, 1e-8))));
		vec3 skyEncoded = sqrt(max(vec3_splat(0.0), skyRadiance * (GI_PI / max(weights, 1e-8))));
		vec4 previous = vec4_splat(0.0), previousSky = vec4_splat(0.0);
		if (retained)
		{
			vec2 uv = (vec2(slot * 8 + local) + 0.5) / (giAtlasSize() * 8.0);
			previous = texture2DLod(s_giIrradiance, uv, 0.0);
			previousSky = texture2DLod(s_giSkyIrradiance, uv, 0.0);
		}
		vec3 result = valid ? blendIrradiance(encoded, previous, hysteresis) : vec3_splat(0.0);
		vec3 skyResult = valid ? blendIrradiance(skyEncoded, previousSky, hysteresis) : vec3_splat(0.0);
		imageStore(s_giIrradianceOutput, slot * 8 + local, vec4(result, valid ? 1.0 : 0.0));
		imageStore(s_giSkyOutput, slot * 8 + local, vec4(skyResult, valid ? 1.0 : 0.0));
	}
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
			distance = min(1.0, distance / u_giSpacing.w);
			moments += vec2(distance, distance * distance) * weight;
			weights += weight;
		}
		moments /= max(weights, 1e-12);
		imageStore(s_giDistanceOutput, slot * 18 + local,
			vec4(moments, 0.0, 0.0));
	}
}
