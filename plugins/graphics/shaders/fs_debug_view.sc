$input v_texcoord0
/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "../common/common.sh"
#include "surface.sh"
SAMPLER2D(s_emissive, 3);
SAMPLER2D(s_directDiffuse, 5);
SAMPLER2D(s_directSpecular, 6);
SAMPLER2D(s_skyDiffuse, 7);
SAMPLER2D(s_indirectDiffuse, 8);
SAMPLER2D(s_debugGrid, 9);
SAMPLER2D(s_debugDirectional, 10);
SAMPLERCUBEARRAY(s_debugPoint, 11);
SAMPLER2DARRAY(s_debugSpot, 12);
uniform vec4 u_debugView[4]; // mode / viewport / exposure, budgets / layer, face / availability, shadow splits.

vec3 budgetColor(float _ratio)
{
	if (_ratio <= 0.5) { return mix(vec3(0.04, 0.25, 0.13), vec3(0.15, 0.8, 0.28), _ratio * 2.0); }
	if (_ratio <= 1.0) { return mix(vec3(0.15, 0.8, 0.28), vec3(1.0, 0.8, 0.08), (_ratio - 0.5) * 2.0); }
	if (_ratio <= 2.0) { return mix(vec3(1.0, 0.8, 0.08), vec3(1.0, 0.08, 0.04), _ratio - 1.0); }
	return vec3(0.85, 0.05, 0.7);
}
uint digit(int _digit)
{
	if (_digit == 0) { return 31599u; } if (_digit == 1) { return 29850u; }
	if (_digit == 2) { return 29671u; } if (_digit == 3) { return 31207u; }
	if (_digit == 4) { return 18925u; } if (_digit == 5) { return 31183u; }
	if (_digit == 6) { return 31695u; } if (_digit == 7) { return 18727u; }
	if (_digit == 8) { return 31727u; } return 31215u;
}
bool numberPixel(vec2 _pixel, int _value)
{
	int value = min(_value, 99999), digits = 1, divisor = 1;
	for (int ii = 0; ii < 4; ++ii) { if (value / divisor >= 10) { ++digits; divisor *= 10; } }
	float scale = digits < 5 ? 2.0 : 1.5;
	vec2 origin = vec2((32.0 - float(digits * 4 - 1) * scale) * 0.5, 11.0);
	ivec2 p = ivec2(floor((_pixel - origin) / scale));
	if (_pixel.x < origin.x || _pixel.y < origin.y || p.x >= digits * 4 || p.y >= 5 || p.x % 4 == 3) { return false; }
	int column = p.x / 4, power = divisor;
	for (int ii = 0; ii < 5; ++ii) { if (ii < column) { power /= 10; } }
	int d = value / max(power, 1) % 10;
	return (digit(d) & (1u << uint((p.x % 4) + p.y * 3))) != 0u;
}
vec3 faceDirection(vec2 _uv, int _face)
{
	vec3 forward = _face == 0 ? vec3(1, 0, 0) : (_face == 1 ? vec3(-1, 0, 0)
		: (_face == 2 ? vec3(0, 1, 0) : (_face == 3 ? vec3(0, -1, 0) : (_face == 4 ? vec3(0, 0, 1) : vec3(0, 0, -1)))));
	vec3 up = _face == 2 ? vec3(0, 0, -1) : (_face == 3 ? vec3(0, 0, 1) : vec3(0, 1, 0));
	vec2 p = _uv * 2.0 - 1.0; p.y = toClipSpaceY(p.y);
	return forward + cross(up, forward) * p.x + up * p.y;
}
void main()
{
	int view = int(u_debugView[0].x);
	vec2 uv = v_texcoord0;
	vec3 color = vec3_splat(0.0); float alpha = 1.0;
	if (view == 12)
	{
		vec2 pixels = uv * u_debugView[0].yz, tile = floor(pixels / 32.0), local = pixels - tile * 32.0;
		vec2 size = ceil(u_debugView[0].yz / 32.0);
		vec2 counts = texture2DLod(s_debugGrid, (tile + 0.5) / size, 0.0).rg;
		float value = view == 13 ? counts.y : counts.x;
		float limit = view == 12 ? u_debugView[1].x : (view == 13 ? u_debugView[1].y : u_debugView[1].z);
		vec4 normal = texture2D(s_normal, uv);
		float shading = normal.a > 0.5 ? 0.8 + 0.2 * abs(normalize(decodeNormalUint(normal.xyz)).y) : 1.0;
		color = budgetColor(value / max(limit, 1.0)) * shading;
		if (min(local.x, local.y) < 1.0) { color *= 0.4; }
		if (numberPixel(local, int(value + 0.5)))
		{ color = vec3_splat(dot(color, vec3(0.2126, 0.7152, 0.0722)) < 0.4 ? 0.95 : 0.02); }
	}
	else if (view == 13 || view == 14)
	{
		vec4 normal = texture2D(s_normal, uv);
		if (normal.a < 0.5) { color = vec3_splat(0.04); }
		else
		{
			vec2 size = ceil(u_debugView[0].yz / 32.0);
			vec2 sampleUv = view == 14 ? uv * u_debugView[0].yz / (size * 32.0) : uv;
			vec2 counts = texture2DLod(s_debugGrid, sampleUv, 0.0).rg;
			float value = view == 13 ? counts.y : counts.x;
			float limit = view == 13 ? u_debugView[1].y : u_debugView[1].z;
			float shading = 0.65 + 0.35 * abs(normalize(decodeNormalUint(normal.xyz)).y);
			color = view == 14 || value > 0.0 ? budgetColor(value / max(limit, 1.0)) * shading : vec3_splat(0.12 * shading);
		}
	}
	else if (view >= 15 && view <= 17)
	{
		float aspect = u_debugView[0].y / u_debugView[0].z;
		float imageAspect = view == 15 ? 4.0 : 1.0;
		vec2 fit = aspect > imageAspect ? vec2(aspect / imageAspect, 1.0) : vec2(1.0, imageAspect / aspect);
		vec2 image = (uv - 0.5) * fit + 0.5;
		color = vec3_splat(0.04);
		if (all(greaterThanEqual(image, vec2_splat(0.0))) && all(lessThanEqual(image, vec2_splat(1.0))) && u_debugView[2].y > 0.5)
		{
			float depth = view == 15 ? texture2DLod(s_debugDirectional, image, 0.0).r
				: (view == 16 ? textureCubeArrayLod(s_debugPoint, vec4(faceDirection(image, int(u_debugView[2].x)), u_debugView[1].w), 0.0).r
				: texture2DArrayLod(s_debugSpot, vec3(image, u_debugView[1].w), 0.0).r);
			color = vec3_splat(depth);
		}
	}
	else if (view == 19) { color = u_debugView[2].z > 0.5 ? texture2D(s_debugGrid, uv).rgb : vec3_splat(0.0); }
	else
	{
		vec4 normal = texture2D(s_normal, uv); if (normal.a < 0.5) { gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0); return; }
		vec3 material = texture2D(s_material, uv).rgb;
		if (view == 1) { color = toGammaAccurate(texture2D(s_albedo, uv).rgb); }
		else if (view == 2) { color = normalize(decodeNormalUint(normal.xyz)) * 0.5 + 0.5; }
		else if (view == 3) { color = vec3_splat(material.g); }
		else if (view == 4) { color = vec3_splat(material.r); }
		else if (view == 5) { color = vec3_splat(material.b); }
		else if (view == 6) { color = texture2D(s_emissive, uv).rgb; }
		else if (view == 7) { color = vec3_splat(dot(surfacePosition(uv) - u_sceneCamera.xyz, u_sceneDirection.xyz) / max(u_debugView[3].x, 1.0)); }
		else if (view == 8) { color = texture2D(s_directDiffuse, uv).rgb; }
		else if (view == 9) { color = texture2D(s_directSpecular, uv).rgb; }
		else if (view == 10) { color = texture2D(s_skyDiffuse, uv).rgb; }
		else if (view == 11) { color = texture2D(s_indirectDiffuse, uv).rgb; }
		else if (view == 18) { color = texture2D(s_directDiffuse, uv).rgb + texture2D(s_skyDiffuse, uv).rgb * material.b + texture2D(s_indirectDiffuse, uv).rgb; }
	}
	gl_FragColor = vec4(color, alpha);
}
