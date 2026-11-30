/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

SAMPLER2D(s_meshTransforms, 5);

mat4 meshTransform(vec2 _address)
{
	ivec2 address = ivec2(_address);
	return mtxFromCols(texelFetch(s_meshTransforms, address, 0),
		texelFetch(s_meshTransforms, address + ivec2(1, 0), 0),
		texelFetch(s_meshTransforms, address + ivec2(2, 0), 0),
		texelFetch(s_meshTransforms, address + ivec2(3, 0), 0));
}
