$input a_position, i_data0
$output v_normal, v_texcoord0, v_color0
/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "../common/common.sh"
#include "ddgi.sh"

void main()
{
	ivec2 slot = ivec2(i_data0.xy);
	vec4 probe = giProbe(slot);
	int cascade = slot.y / int(u_giGrid.y);
	vec3 position = probe.xyz + a_position * u_giParameters[2].x;
	gl_Position = mul(u_viewProj, vec4(position, 1.0));
	if (probe.w < 0.5 && u_giParameters[2].z < 0.5 && u_giParameters[1].w < 2.5)
	{ gl_Position = vec4(2.0, 2.0, 2.0, 1.0); }
	v_normal = a_position;
	v_texcoord0 = vec2(slot);
	v_color0 = vec4(cascade == 0 ? vec3(0.2, 0.7, 1.0)
		: (cascade == 1 ? vec3(0.3, 1.0, 0.3)
		: (cascade == 2 ? vec3(1.0, 0.6, 0.1) : vec3(1.0, 0.2, 0.7))), probe.w);
}
