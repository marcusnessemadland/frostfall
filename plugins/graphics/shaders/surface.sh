SAMPLER2D(s_normal, 0);
SAMPLER2D(s_albedo, 1);
SAMPLER2D(s_material, 2);
SAMPLER2D(s_depth, 4);
uniform mat4 u_invSceneViewProj;
uniform vec4 u_sceneCamera; // position, orthographic flag.
uniform vec4 u_sceneDirection;

vec3 surfacePosition(vec2 _uv)
{
	vec3 clip = vec3(_uv * 2.0 - 1.0, toClipSpaceDepth(texture2DLod(s_depth, _uv, 0.0).r));
	clip.y = toClipSpaceY(clip.y);
	return clipToWorld(u_invSceneViewProj, clip);
}
vec3 surfaceView(vec3 _position)
{
	return normalize(mix(u_sceneCamera.xyz - _position, -u_sceneDirection.xyz, u_sceneCamera.w));
}
#if !BGFX_SHADER_TYPE_COMPUTE
vec3 surfaceNormal(vec2 _uv)
{
	vec4 encoded = texture2D(s_normal, _uv);
	if (encoded.w < 0.5) { discard; }
	return normalize(decodeNormalUint(encoded.xyz));
}

#endif
