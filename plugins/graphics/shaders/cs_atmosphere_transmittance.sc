/*
 * Hillaire atmosphere, adapted from bgfx/examples/53-sky2.
 * Copyright 2026 Mateusz Kozdrowicki. All rights reserved.
 * License: https://github.com/bkaradzic/bgfx/blob/master/LICENSE
 */
#include <bgfx_compute.sh>
#include "atmosphere.sh"

IMAGE2D_WO(s_atmosphereOutput, rgba16f, 3);

NUM_THREADS(8, 8, 1)
void main()
{
	ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
	vec2 uv = (vec2(pixel) + 0.5) / vec2(256.0, 64.0);
	float radius, mu;
	atmosphereTransmittanceParams(uv, radius, mu);
	float dt = atmosphereDistance(radius, mu, false) / 40.0;
	vec3 opticalDepth = vec3_splat(0.0);
	for (int ii = 0; ii < 40; ++ii)
	{
		float t = (float(ii) + 0.5) * dt;
		float height = sqrt(radius * radius + t * t + 2.0 * radius * mu * t) - ATMO_BOTTOM;
		vec3 rayleigh, extinction;
		float mie;
		atmosphereMedium(height, rayleigh, mie, extinction);
		opticalDepth += extinction * dt;
	}
	imageStore(s_atmosphereOutput, pixel, vec4(exp(-opticalDepth), 1.0));
}
