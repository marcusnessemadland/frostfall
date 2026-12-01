/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_GRAPHICS_PASS_ATMOSPHERE_H
#define FROST_GRAPHICS_PASS_ATMOSPHERE_H

#include "graphics_p.h"

namespace frost
{

	struct SkyAtmosphereResource
	{
		bgfx::ProgramHandle transmittanceProgram = BGFX_INVALID_HANDLE, scatteringProgram = BGFX_INVALID_HANDLE;
		bgfx::ProgramHandle skyViewProgram = BGFX_INVALID_HANDLE, background = BGFX_INVALID_HANDLE;
		bgfx::TextureHandle transmittance = BGFX_INVALID_HANDLE, scattering = BGFX_INVALID_HANDLE, skyView = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle medium[5] = {};
		bgfx::UniformHandle transmittanceSampler = BGFX_INVALID_HANDLE, scatteringSampler = BGFX_INVALID_HANDLE, skyViewSampler = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle sun = BGFX_INVALID_HANDLE, illuminance = BGFX_INVALID_HANDLE, view = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle inverseViewProjection = BGFX_INVALID_HANDLE;
		float parameters[5][4] = {}, sunDirection[4] = {}, sunIlluminance[4] = {}, viewPosition[4] = {};
		bool active = false, initialized = false;
	};

	struct SkyAtmosphereSystem
	{
		static void startup(ResMutT<SkyAtmosphereResource> _sky)
		{
			FROST_PROFILER_SCOPE("SkyAtmosphereSystem::startup", 0xff66aadd);
			bgfx::setViewName(kRenderPassSkyAtmosphere, "Sky Atmosphere LUTs");
			bgfx::setViewName(kRenderPassSkyBackground, "Sky Background");
			bgfx::setViewMode(kRenderPassSkyAtmosphere, bgfx::ViewMode::Sequential);
			const auto type = bgfx::getRendererType();
			_sky->transmittanceProgram = bgfx::createProgram(bgfx::createEmbeddedShader(s_embeddedShaders, type, "cs_atmosphere_transmittance"), true);
			_sky->scatteringProgram = bgfx::createProgram(bgfx::createEmbeddedShader(s_embeddedShaders, type, "cs_atmosphere_multiple_scattering"), true);
			_sky->skyViewProgram = bgfx::createProgram(bgfx::createEmbeddedShader(s_embeddedShaders, type, "cs_atmosphere_sky_view"), true);
			_sky->background = createProgram("vs_sky", "fs_sky_atmosphere");
			const uint64_t flags = BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
			_sky->transmittance = bgfx::createTexture2D(256, 64, false, 1, bgfx::TextureFormat::RGBA16F, flags);
			_sky->scattering = bgfx::createTexture2D(32, 32, false, 1, bgfx::TextureFormat::RGBA16F, flags);
			_sky->skyView = bgfx::createTexture2D(192, 108, false, 1, bgfx::TextureFormat::RGBA16F, flags);
			bgfx::setName(_sky->transmittance, "Atmosphere transmittance");
			bgfx::setName(_sky->scattering, "Atmosphere multiple scattering");
			bgfx::setName(_sky->skyView, "Atmosphere sky view");
			const char* names[] = { "u_atmoRayleigh", "u_atmoMie", "u_atmoOzone", "u_atmoPlanet", "u_atmoGround" };
			for (uint8_t ii = 0; ii < 5; ++ii) { _sky->medium[ii] = bgfx::createUniform(names[ii], bgfx::UniformType::Vec4); }
			_sky->transmittanceSampler = bgfx::createUniform("s_atmosphereTransmittance", bgfx::UniformType::Sampler);
			_sky->scatteringSampler = bgfx::createUniform("s_atmosphereScattering", bgfx::UniformType::Sampler);
			_sky->skyViewSampler = bgfx::createUniform("s_atmosphereSkyView", bgfx::UniformType::Sampler);
			_sky->sun = bgfx::createUniform("u_atmosphereSun", bgfx::UniformType::Vec4);
			_sky->illuminance = bgfx::createUniform("u_atmosphereIlluminance", bgfx::UniformType::Vec4);
			_sky->view = bgfx::createUniform("u_atmosphereView", bgfx::UniformType::Vec4);
			_sky->inverseViewProjection = bgfx::createUniform("u_invSceneViewProj", bgfx::UniformType::Mat4);
		}

		static void bind(const SkyAtmosphereResource& _sky, uint8_t _textures = 3)
		{
			for (uint8_t ii = 0; ii < 5; ++ii) { bgfx::setUniform(_sky.medium[ii], _sky.parameters[ii]); }
			bgfx::setUniform(_sky.sun, _sky.sunDirection);
			bgfx::setUniform(_sky.illuminance, _sky.sunIlluminance);
			bgfx::setUniform(_sky.view, _sky.viewPosition);
			if (_textures > 0) { bgfx::setTexture(0, _sky.transmittanceSampler, _sky.transmittance); }
			if (_textures > 1) { bgfx::setTexture(1, _sky.scatteringSampler, _sky.scattering); }
			if (_textures > 2) { bgfx::setTexture(2, _sky.skyViewSampler, _sky.skyView); }
		}

		static void update(World& _world, ResT<RenderFrame> _frame, ResT<SceneTargets> _targets, ResT<MeshDrawResource> _draws,
			ResMutT<TransformResource> _transforms, ResT<DirectionalLightResource> _lights,
			QueryT<Entity, const SkyAtmosphereComponent&> _atmospheres, ResMutT<SkyAtmosphereResource> _sky)
		{
			FROST_PROFILER_SCOPE("SkyAtmosphereSystem::update", 0xff66aadd);
			_sky->active = false;
			if (0 == _frame->width || 0 == _frame->height) { return; }
			Entity entity;
			SkyAtmosphereComponent atmosphere;
			_atmospheres.each([&](Entity _entity, const SkyAtmosphereComponent& _component)
			{
				if (!_sky->active && isVisible(_world, _entity)) { entity = _entity; atmosphere = _component; _sky->active = true; }
			});
			if (!_sky->active) { return; }

			const float radius = max(1.0f, atmosphere.bottomRadius);
			const float height = max(0.1f, atmosphere.atmosphereHeight);
			const Vec3 rayleigh = max(atmosphere.rayleighScattering, { 0, 0, 0 });
			const Vec3 ozone = max(atmosphere.ozoneAbsorption, { 0, 0, 0 });
			const Vec3 ground = min(max(atmosphere.groundAlbedo, { 0, 0, 0 }), { 1, 1, 1 });
			const float mie = max(0.0f, atmosphere.mieScattering);
			const float parameters[5][4] = {
				{ rayleigh.x, rayleigh.y, rayleigh.z, max(0.01f, atmosphere.rayleighHeight) },
				{ mie, mie + max(0.0f, atmosphere.mieAbsorption), max(0.01f, atmosphere.mieHeight), clamp(atmosphere.mieAnisotropy, -0.99f, 0.99f) },
				{ ozone.x, ozone.y, ozone.z, max(0.0f, atmosphere.multipleScattering) },
				{ radius, radius + height, 25.0f, 15.0f },
				{ ground.x, ground.y, ground.z, 0 },
			};
			const bool rebuild = !_sky->initialized || 0 != memCmp(parameters, _sky->parameters, sizeof(parameters));
			memCopy(_sky->parameters, parameters, sizeof(parameters));
			float model[16];
			worldTransform(model, _world, entity, *_transforms);
			const Vec3 origin = { model[12], model[13], model[14] };
			Vec3 position = add(mul(sub(_frame->position, origin), 0.001f), { 0, radius, 0 });
			// Keep the observer above the solid planet, without clamping away space views.
			const float viewRadius = max(radius + 0.001f, length(position));
			position = mul(length(position) > 0.0001f ? normalize(position) : Vec3{ 0, 1, 0 }, viewRadius);
			store(_sky->viewPosition, position);
			_sky->viewPosition[3] = viewRadius;
			const auto* light = findDirectionalLight(*_lights, entity);
			const Vec3 sun = NULL != light ? light->direction : Vec3{ 0, 1, 0 };
			store(_sky->sunDirection, sun);
			_sky->sunDirection[3] = cos(toRad(clamp(atmosphere.sunAngularDiameter, 0.01f, 10.0f)) * 0.5f);
			store(_sky->sunIlluminance, NULL != light ? mul(light->component.color, light->component.intensity) : Vec3{ 0, 0, 0 });
			if (rebuild)
			{
				bind(*_sky, 0);
				bgfx::setImage(3, _sky->transmittance, 0, bgfx::Access::Write);
				bgfx::dispatch(kRenderPassSkyAtmosphere, _sky->transmittanceProgram, 32, 8);
				bind(*_sky, 1);
				bgfx::setImage(3, _sky->scattering, 0, bgfx::Access::Write);
				bgfx::dispatch(kRenderPassSkyAtmosphere, _sky->scatteringProgram, 4, 4);
				_sky->initialized = true;
			}
			bind(*_sky, 2);
			bgfx::setImage(3, _sky->skyView, 0, bgfx::Access::Write);
			bgfx::dispatch(kRenderPassSkyAtmosphere, _sky->skyViewProgram, 24, 14);

			bgfx::setViewRect(kRenderPassSkyBackground, 0, 0, _frame->width, _frame->height);
			bgfx::setViewFrameBuffer(kRenderPassSkyBackground, _targets->lighting);
			bgfx::setViewClear(kRenderPassSkyBackground, BGFX_CLEAR_NONE);
			bind(*_sky);
			bgfx::setUniform(_sky->inverseViewProjection, _frame->inverseViewProjection);
			fullscreenTriangle(*_draws);
			bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_EQUAL);
			bgfx::submit(kRenderPassSkyBackground, _sky->background);
		}

		static void shutdown(ResMutT<SkyAtmosphereResource> _sky)
		{
			FROST_PROFILER_SCOPE("SkyAtmosphereSystem::shutdown", 0xff66aadd);
			bgfx::destroy(_sky->transmittanceProgram); bgfx::destroy(_sky->scatteringProgram);
			bgfx::destroy(_sky->skyViewProgram); bgfx::destroy(_sky->background);
			bgfx::destroy(_sky->transmittance); bgfx::destroy(_sky->scattering); bgfx::destroy(_sky->skyView);
			for (auto uniform : _sky->medium) { bgfx::destroy(uniform); }
			const bgfx::UniformHandle uniforms[] = { _sky->transmittanceSampler, _sky->scatteringSampler, _sky->skyViewSampler,
				_sky->sun, _sky->illuminance, _sky->view, _sky->inverseViewProjection };
			for (auto uniform : uniforms) { bgfx::destroy(uniform); }
		}
	};

} // namespace frost

#endif // FROST_GRAPHICS_PASS_ATMOSPHERE_H
