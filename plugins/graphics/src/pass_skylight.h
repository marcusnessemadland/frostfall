/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_GRAPHICS_PASS_SKYLIGHT_H
#define FROST_GRAPHICS_PASS_SKYLIGHT_H

#include "pass_atmosphere.h"

namespace frost
{

	struct SkyLightCapture
	{
		Entity entity;
		bgfx::TextureHandle environment = BGFX_INVALID_HANDLE;
		bgfx::TextureHandle diffuseEnvironment = BGFX_INVALID_HANDLE;
		uint16_t resolution = 0;
		bool captured = false, seen = false;
		Vec3 luminance = { 0, 0, 0 };
	};
	struct SkyLightResource
	{
		bgfx::ProgramHandle capture = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle parameters = BGFX_INVALID_HANDLE;
		std::vector<SkyLightCapture> captures;
	};
	struct SkyLightSystem
	{
		static void startup(ResMutT<SkyLightResource> _sky)
		{
			FROST_PROFILER_SCOPE("SkyLightSystem::startup", 0xff66aadd);
			bgfx::setViewName(kRenderPassSkyCapture, "Sky Capture");
			_sky->capture = bgfx::createProgram(bgfx::createEmbeddedShader(s_embeddedShaders, bgfx::getRendererType(), "cs_sky_capture"), true);
			_sky->parameters = bgfx::createUniform("u_skyCapture", bgfx::UniformType::Vec4);
		}
		static void update(World& _world, ResT<RenderFrame> _frame, ResT<SkyAtmosphereResource> _atmosphere,
			QueryT<Entity, const SkyLightComponent&> _lights, ResMutT<SkyLightResource> _sky)
		{
			FROST_PROFILER_SCOPE("SkyLightSystem::update", 0xff66aadd);
			if (0 == _frame->width || 0 == _frame->height) { return; }
			for (auto& capture : _sky->captures) { capture.seen = false; }
			_lights.each([&](Entity _entity, const SkyLightComponent& _component)
			{
				auto found = std::find_if(_sky->captures.begin(), _sky->captures.end(),
					[&](const SkyLightCapture& _capture) { return _capture.entity == _entity; });
				if (found == _sky->captures.end()) { _sky->captures.push_back({}); found = _sky->captures.end() - 1; found->entity = _entity; }
				SkyLightCapture& capture = *found;
				capture.seen = true;
				capture.luminance = { 0, 0, 0 };
				if (!isVisible(_world, _entity)) { return; }
				capture.luminance = mul(max(_component.color, { 0, 0, 0 }),
					max(0.0f, _component.intensity));
				const uint16_t resolution = uint16_t(clamp(uint32_t(_component.resolution), 8u,
					min(2048u, bgfx::getCaps()->limits.maxTextureSize)));
				if (capture.resolution != resolution)
				{
					if (bgfx::isValid(capture.environment)) { bgfx::destroy(capture.environment); }
					if (bgfx::isValid(capture.diffuseEnvironment)) { bgfx::destroy(capture.diffuseEnvironment); }
					capture.environment = bgfx::createTextureCube(resolution, false, 1, bgfx::TextureFormat::RGBA16F,
						BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_W_CLAMP);
					bgfx::setName(capture.environment, "Sky light raw HDR capture");
					capture.diffuseEnvironment = bgfx::createTextureCube(resolution, false, 1,
						bgfx::TextureFormat::RGBA16F, BGFX_TEXTURE_COMPUTE_WRITE |
						BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_W_CLAMP);
					bgfx::setName(capture.diffuseEnvironment, "Sky light HDR without solar disc");
					capture.resolution = resolution; capture.captured = false;
				}
				if (_component.isStatic && capture.captured) { return; }
				SkyAtmosphereSystem::bind(*_atmosphere);
				const float parameters[] = { float(resolution), _atmosphere->active ? 1.0f : 0.0f, 0, 0 };
				bgfx::setUniform(_sky->parameters, parameters);
				bgfx::setImage(3, capture.environment, 0, bgfx::Access::Write);
				bgfx::setImage(4, capture.diffuseEnvironment, 0, bgfx::Access::Write);
				bgfx::dispatch(kRenderPassSkyCapture, _sky->capture, uint32_t(resolution + 7) / 8, uint32_t(resolution + 7) / 8, 6);
				capture.captured = true;
			});
			std::erase_if(_sky->captures, [](const SkyLightCapture& _capture)
			{
				if (_capture.seen) { return false; }
				if (bgfx::isValid(_capture.environment)) { bgfx::destroy(_capture.environment); }
				if (bgfx::isValid(_capture.diffuseEnvironment)) { bgfx::destroy(_capture.diffuseEnvironment); }
				return true;
			});
		}
		static void shutdown(ResMutT<SkyLightResource> _sky)
		{
			FROST_PROFILER_SCOPE("SkyLightSystem::shutdown", 0xff66aadd);
			for (const auto& capture : _sky->captures)
			{
				if (bgfx::isValid(capture.environment)) { bgfx::destroy(capture.environment); }
				if (bgfx::isValid(capture.diffuseEnvironment)) { bgfx::destroy(capture.diffuseEnvironment); }
			}
			_sky->captures.clear();
			bgfx::destroy(_sky->capture); bgfx::destroy(_sky->parameters);
		}
	};

} // namespace frost

#endif // FROST_GRAPHICS_PASS_SKYLIGHT_H
