/*
 * Hillaire atmosphere, adapted from bgfx/examples/53-sky2.
 * Copyright 2026 Mateusz Kozdrowicki. All rights reserved.
 * License: https://github.com/bkaradzic/bgfx/blob/master/LICENSE
 * Reference: https://sebh.github.io/publications/egsr2020.pdf
 */
#ifndef ATMOSPHERE_SH
#define ATMOSPHERE_SH

uniform vec4 u_atmoRayleigh; // Scattering / km, scale height in km.
uniform vec4 u_atmoMie;      // Scattering, extinction / km, scale height, anisotropy.
uniform vec4 u_atmoOzone;    // Absorption / km, multiple scattering strength.
uniform vec4 u_atmoPlanet;   // Bottom/top radii, ozone center/half width in km.
uniform vec4 u_atmoGround;

#define ATMO_PI 3.14159265359
#define ATMO_BOTTOM u_atmoPlanet.x
#define ATMO_TOP u_atmoPlanet.y

void atmosphereMedium(float _height, out vec3 _rayleigh, out float _mie, out vec3 _extinction)
{
	float rayleighDensity = exp(-max(0.0, _height) / u_atmoRayleigh.w);
	float mieDensity = exp(-max(0.0, _height) / u_atmoMie.z);
	float ozoneDensity = max(0.0, 1.0 - abs(_height - u_atmoPlanet.z) / u_atmoPlanet.w);
	_rayleigh = u_atmoRayleigh.xyz * rayleighDensity;
	_mie = u_atmoMie.x * mieDensity;
	_extinction = _rayleigh + vec3_splat(u_atmoMie.y * mieDensity) + u_atmoOzone.xyz * ozoneDensity;
}

float atmosphereRayleighPhase(float _cosTheta)
{
	return 3.0 * (1.0 + _cosTheta * _cosTheta) / (16.0 * ATMO_PI);
}

float atmosphereMiePhase(float _cosTheta)
{
	float g = u_atmoMie.w;
	float g2 = g * g;
	float d = max(1.0 + g2 - 2.0 * g * _cosTheta, 1e-6);
	return 3.0 * (1.0 - g2) * (1.0 + _cosTheta * _cosTheta) / (8.0 * ATMO_PI * (2.0 + g2) * d * sqrt(d));
}

// Factored radius differences preserve precision close to the ground.
float atmosphereDiscriminant(float _radius, float _mu, float _sphere)
{
	return _radius * _radius * _mu * _mu + (_sphere - _radius) * (_sphere + _radius);
}

bool atmosphereHitsGround(float _radius, float _mu)
{
	return _mu < 0.0 && atmosphereDiscriminant(_radius, _mu, ATMO_BOTTOM) >= 0.0;
}

float atmosphereDistance(float _radius, float _mu, bool _ground)
{
	float sphere = _ground ? ATMO_BOTTOM : ATMO_TOP;
	float root = sqrt(max(0.0, atmosphereDiscriminant(_radius, _mu, sphere)));
	return max(0.0, -_radius * _mu + (_ground ? -root : root));
}

// Map the unit square to texel centers and back. All LUTs include their endpoints.
vec2 atmosphereSubUv(vec2 _uv, vec2 _size) { return (saturate(_uv) * (_size - 1.0) + 0.5) / _size; }
vec2 atmosphereUnitUv(vec2 _uv, vec2 _size) { return saturate((_uv * _size - 0.5) / (_size - 1.0)); }

vec2 atmosphereTransmittanceUv(float _radius, float _mu)
{
	float r = clamp(_radius, ATMO_BOTTOM, ATMO_TOP);
	float h = sqrt((ATMO_TOP - ATMO_BOTTOM) * (ATMO_TOP + ATMO_BOTTOM));
	float rho = sqrt(max(0.0, (r - ATMO_BOTTOM) * (r + ATMO_BOTTOM)));
	float distance = atmosphereDistance(r, _mu, false);
	float minimum = ATMO_TOP - r;
	return atmosphereSubUv(vec2((distance - minimum) / max(rho + h - minimum, 1e-6), rho / h), vec2(256.0, 64.0));
}

void atmosphereTransmittanceParams(vec2 _uv, out float _radius, out float _mu)
{
	vec2 uv = atmosphereUnitUv(_uv, vec2(256.0, 64.0));
	float h2 = (ATMO_TOP - ATMO_BOTTOM) * (ATMO_TOP + ATMO_BOTTOM);
	float rho = uv.y * sqrt(h2);
	_radius = sqrt(rho * rho + ATMO_BOTTOM * ATMO_BOTTOM);
	float minimum = ATMO_TOP - _radius;
	float distance = mix(minimum, rho + sqrt(h2), uv.x);
	_mu = distance <= 0.0 ? 1.0 : clamp((h2 - rho * rho - distance * distance) / (2.0 * _radius * distance), -1.0, 1.0);
}

vec2 atmosphereScatteringUv(float _radius, float _sunCos)
{
	return atmosphereSubUv(vec2(_sunCos * 0.5 + 0.5, (_radius - ATMO_BOTTOM) / (ATMO_TOP - ATMO_BOTTOM)), vec2_splat(32.0));
}

float atmosphereHorizon(float _radius)
{
	float rho = sqrt(max(0.0, (_radius - ATMO_BOTTOM) * (_radius + ATMO_BOTTOM)));
	return ATMO_PI - acos(clamp(rho / _radius, 0.0, 1.0));
}

// Hillaire's nonlinear mapping concentrates samples around the horizon and sun.
vec2 atmosphereSkyUv(float _radius, float _viewCos, float _azimuthCos)
{
	float horizon = atmosphereHorizon(_radius);
	float zenith = acos(clamp(_viewCos, -1.0, 1.0));
	float y = zenith < horizon
		? (1.0 - sqrt(saturate(1.0 - zenith / horizon))) * 0.5
		: 0.5 + 0.5 * sqrt(saturate((zenith - horizon) / max(ATMO_PI - horizon, 1e-5)));
	return atmosphereSubUv(vec2(sqrt(saturate(0.5 - 0.5 * _azimuthCos)), y), vec2(192.0, 108.0));
}

void atmosphereSkyParams(vec2 _uv, float _radius, out float _viewCos, out float _azimuthCos)
{
	vec2 uv = atmosphereUnitUv(_uv, vec2(192.0, 108.0));
	float horizon = atmosphereHorizon(_radius);
	float coord = uv.y < 0.5 ? 1.0 - 2.0 * uv.y : 2.0 * uv.y - 1.0;
	float zenith = uv.y < 0.5 ? horizon * (1.0 - coord * coord) : horizon + (ATMO_PI - horizon) * coord * coord;
	_viewCos = cos(zenith);
	_azimuthCos = 1.0 - 2.0 * uv.x * uv.x;
}

#endif // ATMOSPHERE_SH
