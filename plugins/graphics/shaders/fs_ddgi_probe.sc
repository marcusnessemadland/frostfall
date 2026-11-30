$input v_normal, v_texcoord0, v_color0
/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "../common/common.sh"
#include "ddgi.sh"

void main()
{
	ivec2 slot = ivec2(v_texcoord0 + 0.5);
	vec3 normal = normalize(v_normal);
	vec4 encoded = texture2DLod(s_giIrradiance, giUv(slot, normal, 6.0), 0.0);
	vec3 color = encoded.rgb * encoded.rgb / GI_PI;
	if (v_color0.a < 0.5 || encoded.a < 0.5) { color = vec3_splat(0.0); }
	if (u_giParameters[1].w > 0.5 && u_giParameters[1].w < 1.5) { color = v_color0.rgb; }
	else if (u_giParameters[1].w > 1.5 && u_giParameters[1].w < 2.5)
	{
		color = vec3_splat(texture2DLod(s_giDistance, giUv(slot, normal, 16.0), 0.0).r);
	}
	else if (u_giParameters[1].w > 2.5)
	{
		color = v_color0.a > 0.5 && encoded.a > 0.5 ? vec3(0.1, 1.0, 0.1) : vec3(1.0, 0.05, 0.05);
	}
	if (u_giParameters[1].w > 0.5) { color *= u_giParameters[2].y; }
	gl_FragColor = vec4(color, 1.0);
}
