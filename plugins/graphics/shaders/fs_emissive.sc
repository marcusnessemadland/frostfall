$input v_texcoord0
#include "../common/common.sh"
SAMPLER2D(s_normal, 0);
SAMPLER2D(s_emissive, 3);
void main()
{
	if (texture2D(s_normal, v_texcoord0).w < 0.5) { discard; }
	gl_FragColor = vec4(texture2D(s_emissive, v_texcoord0).rgb, 1.0);
}
