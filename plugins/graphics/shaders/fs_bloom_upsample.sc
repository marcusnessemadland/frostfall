$input v_texcoord0

/*
 * Adapted from bgfx/examples/38-bloom.
 * Copyright 2018 Eric Arnebäck. All rights reserved.
 * License: https://github.com/bkaradzic/bgfx/blob/master/LICENSE
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 */

#include "../common/common.sh"

SAMPLER2D(s_bloomSource, 0);
uniform vec4 u_bloomParameters; // xy: source texel size, z: unused, w: scatter.

void main()
{
	vec2 uv = v_texcoord0;
	vec2 texel = u_bloomParameters.xy;
	vec3 sum = texture2D(s_bloomSource, uv).rgb * 4.0;
	sum += texture2D(s_bloomSource, uv + texel * vec2(-1.0,  0.0)).rgb * 2.0;
	sum += texture2D(s_bloomSource, uv + texel * vec2( 1.0,  0.0)).rgb * 2.0;
	sum += texture2D(s_bloomSource, uv + texel * vec2( 0.0, -1.0)).rgb * 2.0;
	sum += texture2D(s_bloomSource, uv + texel * vec2( 0.0,  1.0)).rgb * 2.0;
	sum += texture2D(s_bloomSource, uv + texel * vec2(-1.0, -1.0)).rgb;
	sum += texture2D(s_bloomSource, uv + texel * vec2( 1.0, -1.0)).rgb;
	sum += texture2D(s_bloomSource, uv + texel * vec2(-1.0,  1.0)).rgb;
	sum += texture2D(s_bloomSource, uv + texel * vec2( 1.0,  1.0)).rgb;
	gl_FragColor = vec4(sum * (1.0 / 16.0), u_bloomParameters.w);
}
