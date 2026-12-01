/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_GRAPHICS_TARGETS_H
#define FROST_GRAPHICS_TARGETS_H

#include <frost/profiler.h>
#include "graphics_p.h"

namespace frost
{
	struct TargetSystem
	{
		static void destroyTargets(SceneTargets& _targets)
		{
			if (bgfx::isValid(_targets.direct)) { bgfx::destroy(_targets.direct); }
			if (bgfx::isValid(_targets.indirect)) { bgfx::destroy(_targets.indirect); }
			_targets.direct = _targets.indirect = BGFX_INVALID_HANDLE;
			for (auto& texture : _targets.light)
			{ if (bgfx::isValid(texture)) { bgfx::destroy(texture); } texture = BGFX_INVALID_HANDLE; }
			if (bgfx::isValid(_targets.lighting)) { bgfx::destroy(_targets.lighting); }
			if (bgfx::isValid(_targets.debug)) { bgfx::destroy(_targets.debug); }
			if (bgfx::isValid(_targets.geometry)) { bgfx::destroy(_targets.geometry); }
			if (bgfx::isValid(_targets.color)) { bgfx::destroy(_targets.color); }
			_targets.lighting = _targets.geometry = BGFX_INVALID_HANDLE;
			_targets.debug = BGFX_INVALID_HANDLE;
			_targets.color = BGFX_INVALID_HANDLE;
			for (auto& texture : _targets.textures)
			{
				if (bgfx::isValid(texture)) { bgfx::destroy(texture); }
				texture = BGFX_INVALID_HANDLE;
			}
			_targets.width = _targets.height = 0;
		}
		static void update(ResT<RenderFrame> _frame, ResMutT<SceneTargets> _targets)
		{
			FROST_PROFILER_SCOPE("TargetSystem::update", 0xff66aadd);

			const uint16_t _width = _frame->width, _height = _frame->height;
			if (0 == _width || 0 == _height || (_targets->width == _width && _targets->height == _height)) { return; }
			destroyTargets(*_targets);
			resize(*_targets, _width, _height);
		}
		static void resize(SceneTargets& _targets, uint16_t _width, uint16_t _height)
		{
			const uint64_t flags = BGFX_TEXTURE_RT | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT
				| BGFX_SAMPLER_MIP_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

			const bgfx::TextureFormat::Enum depthFormat =
				bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::D32F, flags)
				? bgfx::TextureFormat::D32F : bgfx::TextureFormat::D24;

			_targets.textures[0] = bgfx::createTexture2D(_width, _height, false, 1, bgfx::TextureFormat::RGBA8, flags | BGFX_TEXTURE_SRGB);
			_targets.textures[1] = bgfx::createTexture2D(_width, _height, false, 1, bgfx::TextureFormat::RGBA8, flags);
			_targets.textures[2] = bgfx::createTexture2D(_width, _height, false, 1, depthFormat, flags);
			_targets.textures[3] = bgfx::createTexture2D(_width, _height, false, 1, bgfx::TextureFormat::RGBA8, flags);
			_targets.textures[4] = bgfx::createTexture2D(_width, _height, false, 1, bgfx::TextureFormat::RGBA16F, flags);

			const char* names[] = { "G-buffer base color (sRGB)", "G-buffer normal and coverage",
				"G-buffer depth", "G-buffer metallic roughness occlusion", "G-buffer HDR emissive" };

			for (uint8_t ii = 0; ii < FROST_COUNTOF(names); ++ii)
			{
				bgfx::setName(_targets.textures[ii], names[ii]);
			}

			_targets.geometry = bgfx::createFrameBuffer(5, _targets.textures, false);
			_targets.width = _width;
			_targets.height = _height;
			_targets.color = bgfx::createTexture2D(_width, _height, false, 1, bgfx::TextureFormat::RGBA16F, flags);
			bgfx::setName(_targets.color, "Scene HDR color");
			bgfx::Attachment attachments[2];
			attachments[0].init(_targets.color);
			attachments[1].init(_targets.textures[GBuffer::Depth], bgfx::Access::Read, 0, 1, 0, BGFX_ATTACHMENT_READ_ONLY_DEPTH);
			_targets.lighting = bgfx::createFrameBuffer(2, attachments, false);
			const char* lightNames[] = { "Direct diffuse", "Direct specular", "Sky diffuse", "Indirect diffuse" };
			for (uint8_t ii = 0; ii < LightingBuffer::Count; ++ii)
			{
				_targets.light[ii] = bgfx::createTexture2D(_width, _height, false, 1, bgfx::TextureFormat::RGBA16F, flags);
				bgfx::setName(_targets.light[ii], lightNames[ii]);
			}
			bgfx::Attachment lightAttachments[3];
			lightAttachments[0].init(_targets.light[LightingBuffer::DirectDiffuse]);
			lightAttachments[1].init(_targets.light[LightingBuffer::DirectSpecular]);
			lightAttachments[2] = attachments[1];
			_targets.direct = bgfx::createFrameBuffer(3, lightAttachments, false);
			lightAttachments[0].init(_targets.light[LightingBuffer::SkyDiffuse]);
			lightAttachments[1].init(_targets.light[LightingBuffer::IndirectDiffuse]);
			_targets.indirect = bgfx::createFrameBuffer(3, lightAttachments, false);
			// Debug geometry is submitted after lighting and may write scene depth.
			attachments[1].init(_targets.textures[GBuffer::Depth], bgfx::Access::Write, 0, 1, 0, 0);
			_targets.debug = bgfx::createFrameBuffer(2, attachments, false);
		}
		static void shutdown(ResMutT<SceneTargets> _targets)
		{
			FROST_PROFILER_SCOPE("TargetSystem::shutdown", 0xff66aadd);

			destroyTargets(*_targets);



		}
	};

} // namespace frost

#endif // FROST_GRAPHICS_TARGETS_H
