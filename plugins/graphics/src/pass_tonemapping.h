/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_GRAPHICS_PASS_TONEMAPPING_H_HEADER_GUARD
#define FROST_PLUGIN_GRAPHICS_PASS_TONEMAPPING_H_HEADER_GUARD

#include <frost/profiler.h>
#include "graphics_p.h"
#include "pass_bloom.h"

namespace frost
{
	struct ToneMapResource
	{
		bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle s_scene = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle s_bloom = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_outputParameters = BGFX_INVALID_HANDLE;
	};

	struct ToneMapSystem
	{
		static void startup(ResMutT<ToneMapResource> _output)
		{
			FROST_PROFILER_SCOPE("ToneMapSystem::startup", 0xff66aadd);

			bgfx::setViewName(kRenderPassToneMap, "Tone Mapping");

			const bgfx::RendererType::Enum type = bgfx::getRendererType();
			_output->program = bgfx::createProgram(
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "vs_deferred_combine"),
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "fs_deferred_combine"), true);

			_output->s_scene = bgfx::createUniform("s_scene", bgfx::UniformType::Sampler);
			_output->s_bloom = bgfx::createUniform("s_bloom", bgfx::UniformType::Sampler);
			_output->u_outputParameters = bgfx::createUniform("u_outputParameters", bgfx::UniformType::Vec4);

		}

		static void update(ResT<RenderFrame> _frame, ResT<GraphicsDebugSettings> _debug,
			ResT<SceneTargets> _targets, ResT<MeshDrawResource> _draws,
			ResT<ToneMapResource> _output, ResT<GraphicsSettings> _settings, ResT<BloomResource> _bloom, ResT<BloomSettings> _bloomSettings)
		{
			FROST_PROFILER_SCOPE("ToneMapSystem::update", 0xff66aadd);

			if (0 == _frame->width || 0 == _frame->height)
			{
				// Minimized or disconnected display
				return;
			}

			bgfx::setViewRect(kRenderPassToneMap, 0, 0, _frame->width, _frame->height);
			bgfx::setViewFrameBuffer(kRenderPassToneMap, BGFX_INVALID_HANDLE);
			bgfx::setViewClear(kRenderPassToneMap, BGFX_CLEAR_NONE);
			bgfx::setViewTransform(kRenderPassToneMap, NULL, NULL);

			const auto view = _debug->view;
			const bool data = (view >= GraphicsDebugView::BaseColor && view <= GraphicsDebugView::AmbientVisibility)
				|| view == GraphicsDebugView::LinearDepth || (view >= GraphicsDebugView::LightBudget && view <= GraphicsDebugView::SpotShadow)
				|| view == GraphicsDebugView::RayNormals;
			const float bloom = _bloom->active ? clamp(_bloomSettings->intensity, 0.0f, 1.0f) : 0.0f;
			const float parameters[] = { _frame->exposure, _settings->preventBanding && !data ? 1.0f : 0.0f, data ? 1.0f : 0.0f, bloom };
			bgfx::setUniform(_output->u_outputParameters, parameters);
			bgfx::setTexture(0, _output->s_scene, _targets->color);
			bgfx::setTexture(1, _output->s_bloom, _bloom->active ? _bloom->levels[0].texture : _targets->color,
				BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);

			fullscreenTriangle(*_draws);

			bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);

			bgfx::submit(kRenderPassToneMap, _output->program);
		}

		static void shutdown(ResMutT<ToneMapResource> _output)
		{
			FROST_PROFILER_SCOPE("ToneMapSystem::shutdown", 0xff66aadd);

			bgfx::destroy(_output->program);
			bgfx::destroy(_output->s_scene);
			bgfx::destroy(_output->s_bloom);
			bgfx::destroy(_output->u_outputParameters);
		}
	};

} // namespace frost

#endif // FROST_PLUGIN_GRAPHICS_PASS_TONEMAPPING_H_HEADER_GUARD
