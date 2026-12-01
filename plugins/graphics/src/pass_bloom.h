/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_GRAPHICS_PASS_BLOOM_H_HEADER_GUARD
#define FROST_PLUGIN_GRAPHICS_PASS_BLOOM_H_HEADER_GUARD

#include "graphics_p.h"

namespace frost
{

	struct BloomResource
	{
		struct Level
		{
			bgfx::TextureHandle texture = BGFX_INVALID_HANDLE;
			bgfx::FrameBufferHandle framebuffer = BGFX_INVALID_HANDLE;
			uint16_t width = 0, height = 0;
		};
		Level levels[kBloomLevels];
		bgfx::ProgramHandle downsample = BGFX_INVALID_HANDLE;
		bgfx::ProgramHandle upsample = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle s_bloomSource = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_bloomParameters = BGFX_INVALID_HANDLE;
		uint16_t width = 0, height = 0;
		uint8_t count = 0;
		bool active = false;
	};

	// Pyramidal HDR scattering, following bgfx/examples/38-bloom and Jimenez's
	// "Next Generation Post Processing in Call of Duty: Advanced Warfare".
	struct BloomSystem
	{
		static void startup(ResMutT<BloomResource> _bloom)
		{
			FROST_PROFILER_SCOPE("BloomSystem::startup", 0xff66aadd);
			_bloom->downsample = createProgram("vs_deferred_light", "fs_bloom_downsample");
			_bloom->upsample = createProgram("vs_deferred_light", "fs_bloom_upsample");
			_bloom->s_bloomSource = bgfx::createUniform("s_bloomSource", bgfx::UniformType::Sampler);
			_bloom->u_bloomParameters = bgfx::createUniform("u_bloomParameters", bgfx::UniformType::Vec4);
			const char* downNames[] = { "Bloom Downsample 1/2", "Bloom Downsample 1/4", "Bloom Downsample 1/8",
				"Bloom Downsample 1/16", "Bloom Downsample 1/32", "Bloom Downsample 1/64" };
			const char* upNames[] = { "Bloom Upsample 1/32", "Bloom Upsample 1/16", "Bloom Upsample 1/8",
				"Bloom Upsample 1/4", "Bloom Upsample 1/2" };
			for (uint8_t ii = 0; ii < kBloomLevels; ++ii)
			{
				bgfx::setViewName(kRenderPassBloomDownsample + ii, downNames[ii]);
				if (ii + 1 < kBloomLevels) { bgfx::setViewName(kRenderPassBloomUpsample + ii, upNames[ii]); }
			}
		}

		static void destroyTargets(BloomResource& _bloom)
		{
			for (auto& level : _bloom.levels)
			{
				if (bgfx::isValid(level.framebuffer)) { bgfx::destroy(level.framebuffer); }
				if (bgfx::isValid(level.texture)) { bgfx::destroy(level.texture); }
				level = BloomResource::Level{};
			}
			_bloom.width = _bloom.height = _bloom.count = 0;
			_bloom.active = false;
		}

		static void resize(BloomResource& _bloom, uint16_t _width, uint16_t _height)
		{
			destroyTargets(_bloom);
			_bloom.width = _width;
			_bloom.height = _height;
			const uint64_t flags = BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
			for (auto& level : _bloom.levels)
			{
				_width = std::max<uint16_t>(1, (_width + 1) / 2);
				_height = std::max<uint16_t>(1, (_height + 1) / 2);
				level.width = _width;
				level.height = _height;
				level.texture = bgfx::createTexture2D(_width, _height, false, 1, bgfx::TextureFormat::RGBA16F, flags);
				level.framebuffer = bgfx::createFrameBuffer(1, &level.texture, false);
				bgfx::setName(level.texture, "Bloom HDR pyramid");
				++_bloom.count;
				if (1 == _width && 1 == _height) { break; }
			}
		}

		static void setView(bgfx::ViewId _view, const BloomResource::Level& _level)
		{
			bgfx::setViewRect(_view, 0, 0, _level.width, _level.height);
			bgfx::setViewFrameBuffer(_view, _level.framebuffer);
			bgfx::setViewClear(_view, BGFX_CLEAR_NONE);
			bgfx::setViewTransform(_view, NULL, NULL);
		}

		static void update(ResT<RenderFrame> _frame, ResT<SceneTargets> _targets,
			ResT<MeshDrawResource> _draws, ResT<BloomSettings> _settings,
			ResT<GraphicsDebugSettings> _debug, ResMutT<BloomResource> _bloom)
		{
			FROST_PROFILER_SCOPE("BloomSystem::update", 0xff66aadd);
			_bloom->active = false;
			if (!_settings->enabled || _settings->intensity <= 0.0f || _debug->view != GraphicsDebugView::Lit
				|| 0 == _frame->width || 0 == _frame->height) { return; }
			if (_bloom->width != _frame->width || _bloom->height != _frame->height)
			{
				resize(*_bloom, _frame->width, _frame->height);
			}

			const uint32_t sampler = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
			bgfx::TextureHandle source = _targets->color;
			uint16_t width = _frame->width, height = _frame->height;
			for (uint8_t ii = 0; ii < _bloom->count; ++ii)
			{
				const auto& level = _bloom->levels[ii];
				const bgfx::ViewId view = kRenderPassBloomDownsample + ii;
				setView(view, level);
				const float parameters[] = { 1.0f / width, 1.0f / height, 0 == ii ? _frame->exposure : 0.0f, 0 };
				bgfx::setUniform(_bloom->u_bloomParameters, parameters);
				bgfx::setTexture(0, _bloom->s_bloomSource, source, sampler);
				fullscreenTriangle(*_draws);
				bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
				bgfx::submit(view, _bloom->downsample);
				source = level.texture;
				width = level.width;
				height = level.height;
			}

			// Blend each filtered coarse level into the existing finer level. A convex
			// combination keeps the kernel normalized regardless of pyramid length.
			for (uint8_t ii = _bloom->count - 1; ii > 0; --ii)
			{
				const auto& coarse = _bloom->levels[ii];
				const auto& fine = _bloom->levels[ii - 1];
				const bgfx::ViewId view = kRenderPassBloomUpsample + kBloomLevels - 1 - ii;
				setView(view, fine);
				const float parameters[] = { 1.0f / coarse.width, 1.0f / coarse.height, 0,
					clamp(_settings->scatter, 0.0f, 1.0f) };
				bgfx::setUniform(_bloom->u_bloomParameters, parameters);
				bgfx::setTexture(0, _bloom->s_bloomSource, coarse.texture, sampler);
				fullscreenTriangle(*_draws);
				bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA));
				bgfx::submit(view, _bloom->upsample);
			}
			_bloom->active = true;
		}

		static void shutdown(ResMutT<BloomResource> _bloom)
		{
			FROST_PROFILER_SCOPE("BloomSystem::shutdown", 0xff66aadd);
			destroyTargets(*_bloom);
			bgfx::destroy(_bloom->downsample);
			bgfx::destroy(_bloom->upsample);
			bgfx::destroy(_bloom->s_bloomSource);
			bgfx::destroy(_bloom->u_bloomParameters);
		}
	};

} // namespace frost

#endif // FROST_PLUGIN_GRAPHICS_PASS_BLOOM_H_HEADER_GUARD
