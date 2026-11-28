/*
 * Hillaire atmosphere, adapted from bgfx/examples/53-sky2.
 * Copyright 2026 Mateusz Kozdrowicki. All rights reserved.
 * License: https://github.com/bkaradzic/bgfx/blob/master/LICENSE
 */
#include <bgfx_compute.sh>
#include "atmosphere_render.sh"

IMAGE2D_WO(s_atmosphereOutput, rgba16f, 3);

NUM_THREADS(8, 8, 1)
void main()
{
	ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
	vec2 uv = atmosphereUnitUv((vec2(pixel) + 0.5) / 32.0, vec2_splat(32.0));
	float sunCos = uv.x * 2.0 - 1.0;
	float radius = mix(ATMO_BOTTOM + 0.001, ATMO_TOP - 0.001, uv.y);
	vec3 sun = vec3(sqrt(max(0.0, 1.0 - sunCos * sunCos)), 0.0, sunCos);
	vec3 luminance = vec3_splat(0.0);
	vec3 transfer = vec3_splat(0.0);
	for (int a = 0; a < 8; ++a)
	{
		for (int b = 0; b < 8; ++b)
		{
			float mu = 1.0 - 2.0 * (float(a) + 0.5) / 8.0;
			float sine = sqrt(max(0.0, 1.0 - mu * mu));
			float phi = 2.0 * ATMO_PI * (float(b) + 0.5) / 8.0;
			vec3 direction = vec3(sine * cos(phi), sine * sin(phi), mu);
			bool ground = atmosphereHitsGround(radius, mu);
			float dt = atmosphereDistance(radius, mu, ground) / 20.0;
			vec3 throughput = vec3_splat(1.0);
			for (int ii = 0; ii < 20; ++ii)
			{
				vec3 p = vec3(0.0, 0.0, radius) + direction * ((float(ii) + 0.5) * dt);
				float r = length(p);
				float sunMu = dot(p, sun) / r;
				vec3 rayleigh, extinction;
				float mie;
				atmosphereMedium(r - ATMO_BOTTOM, rayleigh, mie, extinction);
				vec3 scatter = rayleigh + vec3_splat(mie);
				vec3 stepTransmittance = exp(-extinction * dt);
				vec3 integral = throughput * scatter * (vec3_splat(1.0) - stepTransmittance) / max(extinction, vec3_splat(1e-7));
				// Isotropic phase is the multiple-scattering approximation, per Hillaire.
				luminance += integral * atmosphereSunTransmittance(r, sunMu) / (4.0 * ATMO_PI);
				transfer += integral;
				throughput *= stepTransmittance;
			}
			if (ground)
			{
				vec3 p = vec3(0.0, 0.0, radius) + direction * (dt * 20.0);
				float sunMu = dot(normalize(p), sun);
				luminance += throughput * atmosphereSunTransmittance(ATMO_BOTTOM, sunMu) * max(0.0, sunMu) * u_atmoGround.rgb / ATMO_PI;
			}
		}
	}
	vec3 scattering = (luminance / 64.0) / max(vec3_splat(1.0) - transfer / 64.0, vec3_splat(1e-4));
	imageStore(s_atmosphereOutput, pixel, vec4(scattering, 1.0));
}
