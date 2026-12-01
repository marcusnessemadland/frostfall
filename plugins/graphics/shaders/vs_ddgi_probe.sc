$input a_position, i_data0
$output v_normal, v_texcoord0, v_color0
/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "../common/common.sh"
#include "ddgi.sh"
uniform vec4 u_debugProbe; // radius, inverse exposure, show inactive, view.

void main()
{
	ivec2 slot = ivec2(i_data0.xy);
	vec4 probe = giProbe(slot);
	vec3 position = probe.xyz + a_position * u_debugProbe.x;
	gl_Position = mul(u_viewProj, vec4(position, 1.0));
	if (probe.w < 0.5 && u_debugProbe.z < 0.5 && u_debugProbe.w < 3.5)
	{ gl_Position = vec4(2.0, 2.0, 2.0, 1.0); }
	v_normal = a_position;
	v_texcoord0 = vec2(slot);
	v_color0 = vec4(0.0, 0.0, 0.0, probe.w);
}
