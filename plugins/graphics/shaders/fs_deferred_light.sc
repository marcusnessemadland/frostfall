$input v_texcoord0
#include "../common/common.sh"
#include "surface.sh"
#include "shadow.sh"
#include "pbr.sh"
uniform vec4 u_sunDirection;
uniform vec4 u_sunLuminance;
void main()
{
	vec3 normal = surfaceNormal(v_texcoord0);
	vec3 position = surfacePosition(v_texcoord0);
	vec3 baseColor = texture2D(s_albedo, v_texcoord0).rgb;
	vec3 parameters = texture2D(s_material, v_texcoord0).rgb;
	gl_FragColor = vec4(evaluatePbr(normal, surfaceView(position), u_sunDirection.xyz, baseColor, parameters.r, parameters.g)
		* u_sunLuminance.rgb * shadowVisibility(position, normal), 0.0);
}
