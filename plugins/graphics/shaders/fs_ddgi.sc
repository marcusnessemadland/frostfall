$input v_texcoord0
/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "../common/common.sh"
#include "surface.sh"
#include "ddgi.sh"

void main()
{
	vec3 normal = surfaceNormal(v_texcoord0);
	vec3 position = surfacePosition(v_texcoord0);
	vec3 albedo = texture2D(s_albedo, v_texcoord0).rgb;
	vec3 material = texture2D(s_material, v_texcoord0).rgb;
	vec3 sky, indirect;
	giSampleLighting(position, normal, surfaceView(position), sky, indirect);
	vec3 diffuse = albedo * (0.96 * (1.0 - material.r) / GI_PI);
	gl_FragData[0] = vec4(sky * diffuse * u_giParameters[1].z, 0.0);
	gl_FragData[1] = vec4(indirect * diffuse * u_giParameters[1].z, 0.0);
}
