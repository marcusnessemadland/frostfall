$input a_position, i_data0
/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "../common/common.sh"
#include "instance.sh"
uniform vec4 u_debugView[4];
void main()
{
	gl_Position = mul(u_viewProj, mul(meshTransform(i_data0.xy), vec4(a_position, 1.0)));
	if (u_debugView[2].w < 0.5)
	{
		// Preserve 32-pixel tiles when the viewport has a partial final row/column.
		if (any(greaterThan(abs(gl_Position.xy), vec2_splat(gl_Position.w)))) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); }
		else
		{
			vec2 scale = u_debugView[0].yz / (ceil(u_debugView[0].yz / 32.0) * 32.0);
			gl_Position.xy = gl_Position.xy * scale + vec2(scale.x - 1.0, -toClipSpaceY(1.0) * (1.0 - scale.y)) * gl_Position.w;
		}
	}
}
