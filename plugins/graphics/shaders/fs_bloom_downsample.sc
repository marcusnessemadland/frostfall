$input v_texcoord0

/*
 * Adapted from bgfx/examples/38-bloom.
 * Copyright 2018 Eric Arnebäck. All rights reserved.
 * License: https://github.com/bkaradzic/bgfx/blob/master/LICENSE
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 */

#include "../common/common.sh"

SAMPLER2D(s_bloomSource, 0);
uniform vec4 u_bloomParameters; // xy: source texel size, z: first-level exposure, w: scatter.

vec4 bloomGroup(vec3 _color, float _weight)
{
	// Karis weighted average on the first reduction only. Normalize afterwards
	// to preserve constant radiance while reducing isolated subpixel fireflies.
	_weight /= 1.0 + dot(_color * u_bloomParameters.z, vec3(0.2126, 0.7152, 0.0722));
	return vec4(_color * _weight, _weight);
}

void main()
{
	vec2 uv = v_texcoord0;
	vec2 texel = u_bloomParameters.xy;
	vec3 a = texture2D(s_bloomSource, uv + texel * vec2(-2.0, -2.0)).rgb;
	vec3 b = texture2D(s_bloomSource, uv + texel * vec2( 0.0, -2.0)).rgb;
	vec3 c = texture2D(s_bloomSource, uv + texel * vec2( 2.0, -2.0)).rgb;
	vec3 d = texture2D(s_bloomSource, uv + texel * vec2(-2.0,  0.0)).rgb;
	vec3 e = texture2D(s_bloomSource, uv).rgb;
	vec3 f = texture2D(s_bloomSource, uv + texel * vec2( 2.0,  0.0)).rgb;
	vec3 g = texture2D(s_bloomSource, uv + texel * vec2(-2.0,  2.0)).rgb;
	vec3 h = texture2D(s_bloomSource, uv + texel * vec2( 0.0,  2.0)).rgb;
	vec3 i = texture2D(s_bloomSource, uv + texel * vec2( 2.0,  2.0)).rgb;
	vec3 j = texture2D(s_bloomSource, uv + texel * vec2(-1.0, -1.0)).rgb;
	vec3 k = texture2D(s_bloomSource, uv + texel * vec2( 1.0, -1.0)).rgb;
	vec3 l = texture2D(s_bloomSource, uv + texel * vec2(-1.0,  1.0)).rgb;
	vec3 m = texture2D(s_bloomSource, uv + texel * vec2( 1.0,  1.0)).rgb;
	vec4 sum = bloomGroup((a + b + d + e) * 0.25, 0.125)
		+ bloomGroup((b + c + e + f) * 0.25, 0.125)
		+ bloomGroup((d + e + g + h) * 0.25, 0.125)
		+ bloomGroup((e + f + h + i) * 0.25, 0.125)
		+ bloomGroup((j + k + l + m) * 0.25, 0.5);
	gl_FragColor = vec4(sum.rgb / sum.a, 1.0);
}
