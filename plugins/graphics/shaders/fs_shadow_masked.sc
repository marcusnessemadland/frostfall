$input v_texcoord0

/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include "../common/common.sh"

#include "material.sh"

void main()
{
	materialAlphaTest(materialBaseColor(v_texcoord0));
	gl_FragColor = vec4_splat(0.0);
}
