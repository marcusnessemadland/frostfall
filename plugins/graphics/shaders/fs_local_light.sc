/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

$input v_texcoord0

#include "../common/common.sh"
#include "pbr.sh"

#include "surface.sh"
SAMPLERCUBEARRAY(s_pointShadows, 6);
SAMPLER2DARRAY(s_spotShadows, 7);
SAMPLERCUBEARRAY(s_staticPointShadows, 8);
SAMPLER2DARRAY(s_staticSpotShadows, 9);
uniform vec4 u_localLight[7];
uniform mat4 u_localProjection;

float localVisibility(vec3 _position, vec3 _normal)
{
	if (u_localLight[6].x < 0.0 || u_localLight[5].w < 0.5) { return 1.0; }
	bool dynamic = u_localLight[5].w > 1.5;
	bool cached = u_localLight[5].w < 1.5 || u_localLight[5].w > 2.5;
	bool spot = u_localLight[1].w > 0.5 && u_localLight[1].w < 1.5;
	vec3 delta = _position + _normal * u_localLight[6].z - u_localLight[0].xyz;
	float depth = length(delta) - u_localLight[6].y;
	vec2 uv;
	vec3 forward = vec3(0.0, 0.0, 1.0);
	vec3 right = vec3(1.0, 0.0, 0.0);
	vec3 up = vec3(0.0, 1.0, 0.0);
	if (spot)
	{
		vec4 clip = mul(u_localProjection, vec4(_position + _normal * u_localLight[6].z, 1.0));
		if (clip.w <= 0.0) { return 1.0; }
		uv = clip.xy / clip.w;
		uv.y = toClipSpaceY(uv.y);
		uv = uv * 0.5 + 0.5;
		if (any(lessThan(uv, vec2_splat(0.0))) || any(greaterThan(uv, vec2_splat(1.0))))
		{ return 1.0; }
		depth = dot(delta, u_localLight[2].xyz) - u_localLight[6].y;
		forward = u_localLight[2].xyz;
		right = normalize(cross(u_localLight[4].xyz, forward));
		up = cross(forward, right);
		float cosine = u_localLight[2].w;
		float tangent = sqrt(max(0.0, 1.0 - cosine * cosine)) / max(cosine, 0.0001);
		right *= tangent; up *= tangent;
	}
	else
	{
		// Align the PCF grid with the dominant cubemap face. Direction samples beyond
		// its edge naturally continue onto the adjacent face.
		vec3 extent = abs(delta);
		float major = max(extent.x, max(extent.y, extent.z));
		if (major <= 0.000001) { return 1.0; }
		if (extent.x >= extent.y && extent.x >= extent.z)
		{
			forward = vec3(sign(delta.x), 0.0, 0.0);
			right = vec3(0.0, 0.0, 1.0);
		}
		else if (extent.y >= extent.z)
		{
			forward = vec3(0.0, sign(delta.y), 0.0);
			up = vec3(0.0, 0.0, 1.0);
		}
		else { forward.z = sign(delta.z); }
		uv = vec2(dot(delta, right), dot(delta, up)) / major * 0.5 + 0.5;
	}
	depth /= u_localLight[0].w;
	float plane = dot(delta, _normal);
	float texel = u_localLight[6].w;
	vec2 pixel = uv / texel - 0.5;
	vec2 base = floor(pixel), fraction = fract(pixel);
	float visibility = 0.0;
	// A bilinearly interpolated 3x3 comparison kernel covers 4x4 texels. Interior
	// weights sum to one; only the outer rows and columns depend on subtexel position.
	for (int yy = -1; yy <= 2; ++yy)
	{
		float weightY = yy == -1 ? 1.0 - fraction.y : (yy == 2 ? fraction.y : 1.0);
		for (int xx = -1; xx <= 2; ++xx)
		{
			float weightX = xx == -1 ? 1.0 - fraction.x : (xx == 2 ? fraction.x : 1.0);
			vec2 sampleUv = (base + vec2(float(xx), float(yy)) + 0.5) * texel;
			float sampleDepth = 1.0;
			vec3 direction;
			if (spot)
			{
				vec3 coordinate = vec3(clamp(sampleUv, vec2_splat(0.5 * texel),
					vec2_splat(1.0 - 0.5 * texel)), u_localLight[6].x);
				direction = forward + right * (coordinate.x * 2.0 - 1.0)
					+ up * toClipSpaceY(coordinate.y * 2.0 - 1.0);
				if (dynamic) { sampleDepth = texture2DArrayLod(s_spotShadows, coordinate, 0.0).r; }
				if (cached)
				{ sampleDepth = min(sampleDepth, texture2DArrayLod(s_staticSpotShadows, coordinate, 0.0).r); }
			}
			else
			{
				direction = forward + right * (sampleUv.x * 2.0 - 1.0)
					+ up * (sampleUv.y * 2.0 - 1.0);
				vec4 coordinate = vec4(direction, u_localLight[6].x);
				if (dynamic) { sampleDepth = textureCubeArrayLod(s_pointShadows, coordinate, 0.0).r; }
				if (cached)
				{ sampleDepth = min(sampleDepth, textureCubeArrayLod(s_staticPointShadows, coordinate, 0.0).r); }
			}
			// Intersect the tap ray with the biased receiver plane, rather than comparing
			// every texel against the center depth (which self-shadows sloped surfaces).
			float facing = dot(direction, _normal);
			float reference = depth;
			if (abs(facing) > 0.0001)
			{
				float distance = max(0.0, plane / facing);
				if (!spot) { distance *= length(direction); }
				reference = (distance - u_localLight[6].y) / u_localLight[0].w;
			}
			visibility += step(reference, sampleDepth) * weightX * weightY;
		}
	}
	return visibility / 9.0;
}


void main()
{
	vec3 normal = surfaceNormal(v_texcoord0);
	vec3 position = surfacePosition(v_texcoord0);
	vec3 delta = u_localLight[0].xyz - position;
	float distance2 = dot(delta, delta);
	float range2 = u_localLight[0].w * u_localLight[0].w;
	if (distance2 >= range2) { discard; }
	vec3 direction = delta * inversesqrt(max(distance2, 0.000001));
	float attenuation = saturate(1.0 - distance2 * distance2 / (range2 * range2));
	attenuation *= attenuation;
	if (u_localLight[1].w > 0.5 && u_localLight[1].w < 1.5)
	{
		float angle = (dot(-direction, u_localLight[2].xyz) - u_localLight[2].w)
			/ max(u_localLight[5].x - u_localLight[2].w, 0.0001);
		attenuation *= saturate(angle) * saturate(angle);
	}
	if (attenuation <= 0.0) { discard; }
	vec3 view = surfaceView(position);
	vec3 baseColor = texture2D(s_albedo, v_texcoord0).rgb;
	vec3 parameters = texture2D(s_material, v_texcoord0).rgb;
	vec3 diffuse = vec3_splat(0.0), specular = vec3_splat(0.0);
	float radius2 = u_localLight[5].y * u_localLight[5].y;
	if (u_localLight[1].w > 1.5)
	{
		// Integrate a finite rectangle using stratified area quadrature. No point-light substitute.
		for (int yy = 0; yy < 4; ++yy)
		{
			for (int xx = 0; xx < 4; ++xx)
			{
				vec3 sampleDelta = delta + u_localLight[3].xyz * u_localLight[3].w * ((float(xx) + 0.5) * 0.5 - 1.0)
					+ u_localLight[4].xyz * u_localLight[4].w * ((float(yy) + 0.5) * 0.5 - 1.0);
				float sampleDistance2 = max(dot(sampleDelta, sampleDelta), 0.000001);
				vec3 sampleDirection = sampleDelta * inversesqrt(sampleDistance2);
				float facing = dot(-sampleDirection, u_localLight[2].xyz);
				if (u_localLight[5].z > 0.5) { facing = abs(facing); }
				vec3 d, s;
				evaluatePbr(normal, view, sampleDirection, baseColor, parameters.r, parameters.g, d, s);
				float weight = max(0.0, facing) / max(sampleDistance2, radius2);
				diffuse += d * weight; specular += s * weight;
			}
		}
		float area = u_localLight[3].w * u_localLight[4].w * 0.25;
		diffuse *= area; specular *= area;
	}
	else
	{
		evaluatePbr(normal, view, direction, baseColor, parameters.r, parameters.g, diffuse, specular);
		diffuse /= max(distance2, radius2); specular /= max(distance2, radius2);
	}
	vec3 illumination = u_localLight[1].rgb * attenuation * localVisibility(position, normal);
	gl_FragData[0] = vec4(diffuse * illumination, 0.0);
	gl_FragData[1] = vec4(specular * illumination, 0.0);
}
