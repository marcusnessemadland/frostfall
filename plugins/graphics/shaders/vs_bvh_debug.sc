$input a_position, i_data0, i_data1
$output v_color0
/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "../common/common.sh"
uniform vec4 u_bvhDebug;
void main()
{
	vec3 position = mix(i_data0.xyz, i_data1.xyz, a_position);
	gl_Position = mul(u_viewProj, vec4(position, 1.0));
	vec3 color = i_data1.w < 0.5 ? vec3(0.05, 0.7, 1.0)
		: (i_data1.w < 1.5 ? vec3(1.0, 0.4, 0.05) : vec3(0.2, 1.0, 0.15));
	v_color0 = vec4(color * u_bvhDebug.x * mix(0.6, 1.0, i_data0.w), 1.0);
}
