$input v_viewDir
/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include <bgfx_shader.sh>
#include "atmosphere_render.sh"

void main()
{
	gl_FragColor = vec4(evaluateAtmosphere(normalize(v_viewDir)), 1.0);
}
