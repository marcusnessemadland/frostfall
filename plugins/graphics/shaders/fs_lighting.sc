$input v_texcoord0
/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "../common/common.sh"
#include "surface.sh"
SAMPLER2D(s_emissive, 3);
SAMPLER2D(s_directDiffuse, 5);
SAMPLER2D(s_directSpecular, 6);
SAMPLER2D(s_skyDiffuse, 7);
SAMPLER2D(s_indirectDiffuse, 8);
void main()
{
	if (texture2D(s_normal, v_texcoord0).a < 0.5) { discard; }
	vec3 directDiffuse = texture2D(s_directDiffuse, v_texcoord0).rgb;
	vec3 directSpecular = texture2D(s_directSpecular, v_texcoord0).rgb;
	vec3 skyDiffuse = texture2D(s_skyDiffuse, v_texcoord0).rgb;
	vec3 indirectDiffuse = texture2D(s_indirectDiffuse, v_texcoord0).rgb;
	float ambientVisibility = texture2D(s_material, v_texcoord0).b;
	vec3 lighting = directDiffuse + directSpecular
		+ skyDiffuse * ambientVisibility + indirectDiffuse;
	gl_FragColor = vec4(lighting + texture2D(s_emissive, v_texcoord0).rgb, 1.0);
}
