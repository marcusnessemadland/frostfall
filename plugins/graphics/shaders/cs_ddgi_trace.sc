/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "../common/common.sh"
#include "ray_scene.sh"
#include "ddgi.sh"

BUFFER_RO(b_giLights, vec4, 1);
IMAGE2D_WO(s_giRays, rgba32f, 2);
SAMPLERCUBE(s_giEnvironment, 7);
SAMPLER2D(s_giCurrentData, 11);

float giVisibility(vec3 _position, vec3 _normal, vec3 _direction, float _distance)
{
	if (dot(_normal, _direction) <= 0.0) { return 0.0; }
	RayHit shadow = traceRay(_position + _normal * 0.005, _direction,
		0.001, max(0.001, _distance - 0.01), 2u, 5u);
	return shadow.ids.x == 0xffffffffu ? 1.0 : 0.0;
}
vec3 giDirect(vec3 _position, vec3 _normal)
{
	vec3 irradiance = vec3_splat(0.0);
	int directional = int(b_giLights[0].x), local = int(b_giLights[0].y);
	for (int light = 0; light < directional; ++light)
	{
		vec3 direction = b_giLights[1 + light * 2].xyz;
		irradiance += b_giLights[2 + light * 2].rgb * max(0.0, dot(_normal, direction))
			* giVisibility(_position, _normal, direction, u_giParameters[0].y);
	}
	for (int light = 0; light < local; ++light)
	{
		int base = 1 + directional * 2 + light * 8;
		vec4 positionRange = b_giLights[base], colorType = b_giLights[base + 1];
		vec4 directionCone = b_giLights[base + 2], right = b_giLights[base + 3];
		vec4 up = b_giLights[base + 4], shape = b_giLights[base + 5];
		vec3 delta = positionRange.xyz - _position;
		float distance2 = dot(delta, delta), range2 = positionRange.w * positionRange.w;
		if (distance2 >= range2 || max(colorType.r, max(colorType.g, colorType.b)) <= 0.0)
		{ continue; }
		float distance = sqrt(max(distance2, 1e-8));
		vec3 direction = delta / distance;
		float attenuation = saturate(1.0 - distance2 * distance2 / (range2 * range2));
		attenuation *= attenuation;
		if (colorType.w > 0.5 && colorType.w < 1.5)
		{
			float cone = saturate((dot(-direction, directionCone.xyz) - directionCone.w)
				/ max(shape.x - directionCone.w, 0.0001));
			attenuation *= cone * cone;
		}
		if (attenuation <= 0.0) { continue; }
		float visibility = b_giLights[base + 7].x > 0.5
			? giVisibility(_position, _normal, direction, distance) : 1.0;
		if (visibility <= 0.0) { continue; }
		float illumination = 0.0;
		float radius2 = shape.y * shape.y;
		if (colorType.w > 1.5)
		{
			// Match the raster light's 4x4 area integration and center visibility.
			for (int y = 0; y < 4; ++y)
			{
				for (int x = 0; x < 4; ++x)
				{
					vec3 sampleDelta = delta + right.xyz * right.w * ((float(x) + 0.5) * 0.5 - 1.0)
						+ up.xyz * up.w * ((float(y) + 0.5) * 0.5 - 1.0);
					float d2 = max(dot(sampleDelta, sampleDelta), 1e-6);
					vec3 l = sampleDelta * inversesqrt(d2);
					float facing = dot(-l, directionCone.xyz);
					if (shape.z > 0.5) { facing = abs(facing); }
					illumination += max(0.0, dot(_normal, l)) * max(0.0, facing)
						/ max(d2, radius2);
				}
			}
			illumination *= right.w * up.w * 0.25;
		}
		else { illumination = max(0.0, dot(_normal, direction)) / max(distance2, radius2); }
		irradiance += colorType.rgb * illumination * attenuation * visibility;
	}
	return irradiance;
}

NUM_THREADS(64, 1, 1)
void main()
{
	int groups = GI_RAYS / 64;
	int ray = int(gl_LocalInvocationID.x) + int(gl_WorkGroupID.x) % groups * 64;
	ivec2 slot = ivec2(int(gl_WorkGroupID.x) / groups, int(gl_WorkGroupID.y));
	int index = giIndex(slot);
	if (index >= int(u_giGrid.w)) { return; }
	ivec2 pixel = giRayPixel(ray, index);
	vec4 probe = texture2DLod(s_giCurrentData, (vec2(slot) + 0.5) / giAtlasSize(), 0.0);
	if (probe.w < 0.5)
	{
		imageStore(s_giRays, pixel, vec4_splat(0.0));
		return;
	}
	vec3 direction = giRayDirection(ray, GI_RAYS, giCell(slot));
	float maxDistance = u_giParameters[0].y;
	RayHit hit = traceRay(probe.xyz, direction, 0.001, maxDistance, 1u, 0u);
	vec3 radiance = vec3_splat(0.0);
	float distance = hit.distance.x;
	if (hit.ids.x == 0xffffffffu)
	{
		radiance = textureCubeLod(s_giEnvironment, direction, 0.0).rgb * u_giSky.rgb;
		distance = 3.402823466e38; // Distinguish escaped sky rays from finite geometry hits.
	}
	else if (hit.frontFace)
	{
		vec3 position = probe.xyz + direction * distance;
		vec3 normal = hit.normal;
		vec3 geometric = hit.geometricNormal;
		if (dot(normal, geometric) < 0.0) { normal = -normal; }
		uint material = rayMaterial(hit.material);
		float footprint = distance * sqrt(4.0 * GI_PI / float(GI_RAYS)) * hit.uvDensity;
		vec3 albedo = rayVector(material) * rayMaterialTexture(material, 0u, hit.uv, footprint).rgb;
		float metallic = rayFloat(material + 7u)
			* rayMaterialTexture(material, 2u, hit.uv, footprint).b;
		vec3 emission = rayVector(material + 4u)
			* rayMaterialTexture(material, 4u, hit.uv, footprint).rgb;
		vec3 irradiance = giDirect(position, geometric) + (GI_HISTORY ? giSample(position, normal, -direction) : vec3_splat(0.0));
		radiance = emission + albedo * (0.96 * (1.0 - metallic) / GI_PI) * irradiance;
	}
	// Classification uses geometric facing for every material, including double-sided walls.
	if (hit.ids.x != 0xffffffffu && !hit.frontFace) { distance = -max(0.001, distance); }
	imageStore(s_giRays, pixel, vec4(clamp(radiance, vec3_splat(0.0),
		vec3_splat(65000.0)), distance));
}
