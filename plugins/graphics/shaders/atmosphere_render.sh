/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef ATMOSPHERE_RENDER_SH
#define ATMOSPHERE_RENDER_SH

#include "atmosphere.sh"

SAMPLER2D(s_atmosphereTransmittance, 0);
SAMPLER2D(s_atmosphereScattering, 1);
SAMPLER2D(s_atmosphereSkyView, 2);
uniform vec4 u_atmosphereSun;         // World direction toward sun, cos angular radius.
uniform vec4 u_atmosphereIlluminance; // Linear RGB illuminance.
uniform vec4 u_atmosphereView;        // Observer relative to planet center in km, radius.

vec3 atmosphereSunTransmittance(float _radius, float _sunCos)
{
	if (atmosphereHitsGround(_radius, _sunCos)) { return vec3_splat(0.0); }
	return texture2DLod(s_atmosphereTransmittance, atmosphereTransmittanceUv(_radius, _sunCos), 0.0).rgb;
}

// Integrated radiance per unit sunlight. Used by the sky-view LUT and space views.
vec3 integrateAtmosphere(vec3 _position, vec3 _direction, vec3 _sun)
{
	float radius = length(_position);
	float mu = dot(_position, _direction) / radius;
	if (radius >= ATMO_TOP)
	{
		float discriminant = atmosphereDiscriminant(radius, mu, ATMO_TOP);
		if (mu >= 0.0 || discriminant < 0.0) { return vec3_splat(0.0); }
		float entry = max(0.0, -radius * mu - sqrt(discriminant));
		_position += _direction * (entry + 0.001);
		radius = length(_position);
		mu = dot(_position, _direction) / radius;
	}
	bool ground = atmosphereHitsGround(radius, mu);
	float distance = atmosphereDistance(radius, mu, ground);
	float phaseR = atmosphereRayleighPhase(dot(_direction, _sun));
	float phaseM = atmosphereMiePhase(dot(_direction, _sun));
	vec3 throughput = vec3_splat(1.0);
	vec3 luminance = vec3_splat(0.0);
	for (int ii = 0; ii < 32; ++ii)
	{
		float a = float(ii) / 32.0;
		float b = float(ii + 1) / 32.0;
		float dt = distance * (b * b - a * a);
		vec3 p = _position + _direction * (distance * a * a + dt * 0.3);
		float r = length(p);
		float sunCos = dot(p, _sun) / r;
		vec3 rayleigh, extinction;
		float mie;
		atmosphereMedium(r - ATMO_BOTTOM, rayleigh, mie, extinction);
		vec3 multiple = texture2DLod(s_atmosphereScattering, atmosphereScatteringUv(r, sunCos), 0.0).rgb * u_atmoOzone.w;
		vec3 source = (rayleigh * phaseR + vec3_splat(mie * phaseM)) * atmosphereSunTransmittance(r, sunCos)
			+ (rayleigh + vec3_splat(mie)) * multiple;
		vec3 stepTransmittance = exp(-extinction * dt);
		luminance += throughput * source * (vec3_splat(1.0) - stepTransmittance) / max(extinction, vec3_splat(1e-7));
		throughput *= stepTransmittance;
	}
	if (ground)
	{
		vec3 p = _position + _direction * distance;
		float sunCos = dot(normalize(p), _sun);
		luminance += throughput * atmosphereSunTransmittance(ATMO_BOTTOM, sunCos) * max(0.0, sunCos) * u_atmoGround.rgb / ATMO_PI;
	}
	return luminance;
}

vec3 evaluateAtmosphere(vec3 _direction, bool _solarDisc)
{
	vec3 up = normalize(u_atmosphereView.xyz);
	vec3 sun = u_atmosphereSun.xyz;
	float radius = u_atmosphereView.w;
	float viewCos = dot(_direction, up);
	float sunCos = dot(sun, up);
	vec3 viewHorizontal = _direction - up * viewCos;
	vec3 sunHorizontal = sun - up * sunCos;
	float horizontalLength = dot(viewHorizontal, viewHorizontal) * dot(sunHorizontal, sunHorizontal);
	float azimuthCos = horizontalLength > 1e-10 ? dot(viewHorizontal, sunHorizontal) / sqrt(horizontalLength) : 1.0;
	vec3 radiance = radius < ATMO_TOP
		? texture2DLod(s_atmosphereSkyView, atmosphereSkyUv(radius, viewCos, azimuthCos), 0.0).rgb
		: integrateAtmosphere(u_atmosphereView.xyz, _direction, sun);
	if (_solarDisc && dot(_direction, sun) >= u_atmosphereSun.w &&
		!atmosphereHitsGround(radius, viewCos))
	{
		// Irradiance to radiance for a uniform solar disc. Integrating the disc recovers the light's illuminance.
		vec3 transmittance = vec3_splat(1.0);
		vec3 position = u_atmosphereView.xyz;
		float discriminant = atmosphereDiscriminant(radius, viewCos, ATMO_TOP);
		if (radius >= ATMO_TOP && viewCos < 0.0 && discriminant >= 0.0)
		{
			position += _direction * max(0.0, -radius * viewCos - sqrt(discriminant) + 0.001);
			radius = length(position);
			viewCos = dot(position, _direction) / radius;
		}
		if (radius < ATMO_TOP) { transmittance = atmosphereSunTransmittance(radius, viewCos); }
		radiance += transmittance / max(ATMO_PI * (1.0 - u_atmosphereSun.w * u_atmosphereSun.w), 1e-7);
	}
	// Keep the solar disc representable in the renderer's RGBA16F targets.
	return min(radiance * u_atmosphereIlluminance.rgb, vec3_splat(65000.0));
}

vec3 evaluateAtmosphere(vec3 _direction)
{
	return evaluateAtmosphere(_direction, true);
}

#endif // ATMOSPHERE_RENDER_SH
