$input v_color0, v_texcoord0

/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include "common.sh"

SAMPLER2D(s_tex, 0);

void main()
{
	// The graphics plugin uses an sRGB backbuffer. ImGui vertex colors are sRGB.
	vec4 color = vec4(toLinearAccurate(v_color0.rgb), v_color0.a);
	gl_FragColor = texture2D(s_tex, v_texcoord0) * color;
}
