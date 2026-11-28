SAMPLER2D(s_baseColorMap, 0);
uniform vec4 u_materialBaseColor;
uniform vec4 u_materialEmissive; // linear emission, alpha cutoff.

vec4 materialBaseColor(vec2 _uv)
{
	return texture2D(s_baseColorMap, _uv) * u_materialBaseColor;
}
void materialAlphaTest(vec4 _baseColor)
{
	if (_baseColor.a < u_materialEmissive.w) { discard; }
}
