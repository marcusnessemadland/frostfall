$input a_position
$output v_viewDir
#include "../common/common.sh"
uniform mat4 u_invSceneViewProj;
void main()
{
	vec4 nearPoint = mul(u_invSceneViewProj, vec4(a_position.xy, toClipSpaceDepth(0.0), 1.0));
	vec4 farPoint = mul(u_invSceneViewProj, vec4(a_position.xy, 1.0, 1.0));
	v_viewDir = farPoint.xyz / farPoint.w - nearPoint.xyz / nearPoint.w;
	gl_Position = vec4(a_position.xy, 1.0, 1.0);
}
