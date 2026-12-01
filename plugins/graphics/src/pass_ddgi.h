/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef FROST_GRAPHICS_PASS_DDGI_H
#define FROST_GRAPHICS_PASS_DDGI_H

#include "pass_light.h"
#include "pass_skylight.h"
#include "ray_scene.h"

namespace frost
{
	struct DiffuseGiResource
	{
		bgfx::ProgramHandle relocate = BGFX_INVALID_HANDLE, trace = BGFX_INVALID_HANDLE;
		bgfx::ProgramHandle blend = BGFX_INVALID_HANDLE, lighting = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle grid = BGFX_INVALID_HANDLE, worldUniform = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle inverseUniform = BGFX_INVALID_HANDLE, parameters = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle skyUniform = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle atlasUniform = BGFX_INVALID_HANDLE, spacingUniform = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle irradianceSampler = BGFX_INVALID_HANDLE, skyIrradianceSampler = BGFX_INVALID_HANDLE, distanceSampler = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle dataSampler = BGFX_INVALID_HANDLE, currentDataSampler = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle raySampler = BGFX_INVALID_HANDLE, skySampler = BGFX_INVALID_HANDLE;
		bgfx::TextureHandle irradiance[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::TextureHandle skyIrradiance[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::TextureHandle distance[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::TextureHandle data[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::TextureHandle rays = BGFX_INVALID_HANDLE, blackSky = BGFX_INVALID_HANDLE;
		bgfx::DynamicVertexBufferHandle lights = BGFX_INVALID_HANDLE;
		std::vector<float> lightData;
		float world[16] = {}, inverse[16] = {}, settings[2][4] = {}, sky[4] = {};
		float spacing[4] = {}, maxDistance = 0;
		Entity volume;
		uint32_t lightCapacity = 0;
		uint16_t counts[3] = {}, rayCount = 0, width = 0, height = 0;
		uint16_t rayWidth = 0, rayHeight = 0;
		uint8_t current = 0;
		bool initialized = false, ready = false;
	};

	struct DiffuseGiSystem
	{
		static void destroyTargets(DiffuseGiResource& _gi)
		{
			for (uint8_t ii = 0; ii < 2; ++ii)
			{
				if (bgfx::isValid(_gi.skyIrradiance[ii])) { bgfx::destroy(_gi.skyIrradiance[ii]); }
				_gi.skyIrradiance[ii] = BGFX_INVALID_HANDLE;
				if (bgfx::isValid(_gi.irradiance[ii])) { bgfx::destroy(_gi.irradiance[ii]); }
				if (bgfx::isValid(_gi.distance[ii])) { bgfx::destroy(_gi.distance[ii]); }
				if (bgfx::isValid(_gi.data[ii])) { bgfx::destroy(_gi.data[ii]); }
				_gi.irradiance[ii] = _gi.distance[ii] = _gi.data[ii] = BGFX_INVALID_HANDLE;
			}
			if (bgfx::isValid(_gi.rays)) { bgfx::destroy(_gi.rays); }
			_gi.rays = BGFX_INVALID_HANDLE;
			_gi.initialized = _gi.ready = false;
		}
		static void startup(ResMutT<DiffuseGiResource> _gi)
		{
			FROST_PROFILER_SCOPE("DiffuseGiSystem::startup", 0xff66aadd);
			const bgfx::Caps* caps = bgfx::getCaps();
			if (0 == (caps->supported & BGFX_CAPS_COMPUTE) || caps->limits.maxComputeBindings < 4 ||
				caps->limits.maxTextureSamplers < 12) { return; }
			const auto type = bgfx::getRendererType();
			_gi->relocate = bgfx::createProgram(
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "cs_ddgi_relocate"), true);
			_gi->trace = bgfx::createProgram(
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "cs_ddgi_trace"), true);
			_gi->blend = bgfx::createProgram(
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "cs_ddgi_blend"), true);
			_gi->lighting = createProgram("vs_deferred_light", "fs_ddgi");
			_gi->grid = bgfx::createUniform("u_giGrid", bgfx::UniformType::Vec4);
			_gi->worldUniform = bgfx::createUniform("u_giWorld", bgfx::UniformType::Mat4);
			_gi->inverseUniform = bgfx::createUniform("u_giInverse", bgfx::UniformType::Mat4);
			_gi->parameters = bgfx::createUniform("u_giParameters", bgfx::UniformType::Vec4, 2);
			_gi->skyUniform = bgfx::createUniform("u_giSky", bgfx::UniformType::Vec4);
			_gi->atlasUniform = bgfx::createUniform("u_giAtlas", bgfx::UniformType::Vec4);
			_gi->spacingUniform = bgfx::createUniform("u_giSpacing", bgfx::UniformType::Vec4);
			_gi->skyIrradianceSampler = bgfx::createUniform("s_giSkyIrradiance", bgfx::UniformType::Sampler);
			_gi->irradianceSampler = bgfx::createUniform("s_giIrradiance", bgfx::UniformType::Sampler);
			_gi->distanceSampler = bgfx::createUniform("s_giDistance", bgfx::UniformType::Sampler);
			_gi->dataSampler = bgfx::createUniform("s_giData", bgfx::UniformType::Sampler);
			_gi->currentDataSampler = bgfx::createUniform("s_giCurrentData", bgfx::UniformType::Sampler);
			_gi->raySampler = bgfx::createUniform("s_giRayData", bgfx::UniformType::Sampler);
			_gi->skySampler = bgfx::createUniform("s_giEnvironment", bgfx::UniformType::Sampler);
			const uint32_t black[6] = {};
			_gi->blackSky = bgfx::createTextureCube(1, false, 1, bgfx::TextureFormat::RGBA8,
				BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_W_CLAMP,
				bgfx::copy(black, sizeof(black)));
			bgfx::setName(_gi->blackSky, "DDGI empty environment");

			bgfx::setViewName(kRenderPassGiRelocate, "DDGI Probe Relocation");
			bgfx::setViewName(kRenderPassGiTrace, "DDGI Trace and Shade");
			bgfx::setViewName(kRenderPassGiBlend, "DDGI Irradiance and Visibility");
			bgfx::setViewName(kRenderPassGiLight, "DDGI Diffuse Lighting");
		}
		static bool resize(DiffuseGiResource& _gi, const ProbeVolumeComponent& _volume,
			const float* _model)
		{
			const uint32_t limit = bgfx::getCaps()->limits.maxTextureSize;
			const uint16_t rays = uint16_t(clamp((uint32_t(_volume.rays) + 63) / 64, 1u, 8u) * 64);
			const float requested = clamp(_volume.spacing, 0.1f, 100.0f);
			uint16_t counts[3];
			float matrix[16]; memCopy(matrix, _model, sizeof(matrix));
			for (uint8_t axis = 0; axis < 3; ++axis)
			{
				const float size = (&_volume.size.x)[axis];
				const Vec3 basis = { _model[axis * 4], _model[axis * 4 + 1], _model[axis * 4 + 2] };
				const float extent = size * length(basis);
				if (!(extent > 0.0f) || extent > requested * 65534.0f) { return false; }
				counts[axis] = uint16_t(max(2.0f, ceil(extent / requested) + 1.0f));
				_gi.spacing[axis] = extent / float(counts[axis] - 1);
				for (uint8_t row = 0; row < 3; ++row)
				{
					matrix[12 + row] -= _model[axis * 4 + row] * size * 0.5f;
					matrix[axis * 4 + row] *= size / float(counts[axis] - 1);
				}
			}
			_gi.spacing[3] = 2.0f * max(_gi.spacing[0], max(_gi.spacing[1], _gi.spacing[2]));
			const uint64_t total = uint64_t(counts[0]) * counts[1] * counts[2];
			if (total > uint64_t(limit / 18) * (limit / 18)) { return false; }
			const uint32_t probes = uint32_t(total);
			const uint16_t width = uint16_t(ceil(sqrt(float(probes))));
			const uint16_t height = uint16_t((probes + width - 1) / width);
			const uint32_t columns = min(probes, limit / rays);
			const uint32_t rows = (probes + columns - 1) / columns;
			if (rows > limit) { return false; }
			const float distance = clamp(_volume.maxDistance, 1.0f, 10000.0f);
			if (0 != memCmp(_gi.world, matrix, sizeof(matrix)) || _gi.maxDistance != distance)
			{ _gi.initialized = false; }
			memCopy(_gi.world, matrix, sizeof(matrix)); mtxInverse(_gi.inverse, matrix);
			_gi.maxDistance = distance;
			if (_gi.rayCount == rays && 0 == memCmp(_gi.counts, counts, sizeof(counts)) &&
				bgfx::isValid(_gi.rays)) { return true; }
			destroyTargets(_gi);
			_gi.rayCount = rays;
			memCopy(_gi.counts, counts, sizeof(counts));
			_gi.width = width; _gi.height = height;
			const uint64_t flags = BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_U_CLAMP |
				BGFX_SAMPLER_V_CLAMP;
			for (uint8_t ii = 0; ii < 2; ++ii)
			{
				_gi.irradiance[ii] = bgfx::createTexture2D(_gi.width * 8, _gi.height * 8, false,
					1, bgfx::TextureFormat::RGBA16F, flags);
				_gi.skyIrradiance[ii] = bgfx::createTexture2D(_gi.width * 8, _gi.height * 8, false,
					1, bgfx::TextureFormat::RGBA16F, flags);
				_gi.distance[ii] = bgfx::createTexture2D(_gi.width * 18, _gi.height * 18, false,
					1, bgfx::TextureFormat::RG32F, flags);
				_gi.data[ii] = bgfx::createTexture2D(_gi.width, _gi.height, false, 1,
					bgfx::TextureFormat::RGBA32F, flags | BGFX_SAMPLER_POINT);
				bgfx::setName(_gi.irradiance[ii], "DDGI bounced irradiance");
				bgfx::setName(_gi.skyIrradiance[ii], "DDGI sky irradiance");
				bgfx::setName(_gi.distance[ii], "DDGI normalized distance moments with borders");
				bgfx::setName(_gi.data[ii], "DDGI relocated probe positions and validity");
			}
			_gi.rayWidth = uint16_t(columns * rays); _gi.rayHeight = uint16_t(rows);
			_gi.rays = bgfx::createTexture2D(_gi.rayWidth, _gi.rayHeight, false, 1,
				bgfx::TextureFormat::RGBA32F, flags | BGFX_SAMPLER_POINT);
			bgfx::setName(_gi.rays, "DDGI ray radiance and signed distance");
			return bgfx::isValid(_gi.skyIrradiance[0]) && bgfx::isValid(_gi.skyIrradiance[1]) && bgfx::isValid(_gi.rays) && bgfx::isValid(_gi.irradiance[0]) &&
				bgfx::isValid(_gi.distance[0]) && bgfx::isValid(_gi.data[0]) &&
				bgfx::isValid(_gi.irradiance[1]) && bgfx::isValid(_gi.distance[1]) &&
				bgfx::isValid(_gi.data[1]);
		}
		static void bind(const DiffuseGiResource& _gi, uint8_t _index)
		{
			const float grid[] = { float(_gi.counts[0]), float(_gi.counts[1]),
				float(_gi.counts[2]), float(uint32_t(_gi.counts[0]) * _gi.counts[1] * _gi.counts[2]) };
			const float atlas[] = { float(_gi.width), float(_gi.height), float(_gi.rayWidth), float(_gi.rayHeight) };
			bgfx::setUniform(_gi.grid, grid);
			bgfx::setUniform(_gi.worldUniform, _gi.world);
			bgfx::setUniform(_gi.inverseUniform, _gi.inverse);
			bgfx::setUniform(_gi.spacingUniform, _gi.spacing);
			bgfx::setUniform(_gi.parameters, _gi.settings, 2);
			bgfx::setTexture(6, _gi.skyIrradianceSampler, _gi.skyIrradiance[_index]);
			bgfx::setUniform(_gi.skyUniform, _gi.sky);
			bgfx::setUniform(_gi.atlasUniform, atlas);
			bgfx::setTexture(8, _gi.irradianceSampler, _gi.irradiance[_index]);
			bgfx::setTexture(9, _gi.distanceSampler, _gi.distance[_index]);
			bgfx::setTexture(10, _gi.dataSampler, _gi.data[_index]);
		}
		static void uploadLights(World& _world, DiffuseGiResource& _gi,
			const DirectionalLightResource& _directional, const LocalLightResource& _local)
		{
			_gi.lightData.assign(4, 0.0f);
			uint32_t directional = 0;
			for (const auto& light : _directional.lights)
			{
				if (!isVisible(_world, light.entity) || light.component.intensity <= 0.0f) { continue; }
				const Vec3 color = mul(light.component.color, light.component.intensity);
				const float data[] = { light.direction.x, light.direction.y, light.direction.z, 0,
					color.x, color.y, color.z, 0 };
				_gi.lightData.insert(_gi.lightData.end(), data, data + 8);
				++directional;
			}
			for (uint32_t ii = 0; ii < _local.count; ++ii)
			{
				const LocalLight& light = *_local.lights.getPtr(ii);
				const float* parameters = reinterpret_cast<const float*>(&light.parameters);
				_gi.lightData.insert(_gi.lightData.end(), parameters, parameters + 28);
				const float flags[] = { light.castShadows ? 1.0f : 0.0f, 0, 0, 0 };
				_gi.lightData.insert(_gi.lightData.end(), flags, flags + 4);
			}
			_gi.lightData[0] = float(directional); _gi.lightData[1] = float(_local.count);
			const uint32_t count = uint32_t(_gi.lightData.size() / 4);
			if (count > _gi.lightCapacity)
			{
				if (bgfx::isValid(_gi.lights)) { bgfx::destroy(_gi.lights); }
				_gi.lightCapacity = max(count, max(32u, _gi.lightCapacity * 2));
				bgfx::VertexLayout layout;
				layout.begin().add(bgfx::Attrib::Position, 4, bgfx::AttribType::Float).end();
				_gi.lights = bgfx::createDynamicVertexBuffer(_gi.lightCapacity, layout,
					BGFX_BUFFER_COMPUTE_READ);
			}
			bgfx::update(_gi.lights, 0, bgfx::copy(_gi.lightData.data(), count * 16));
		}
		static void update(World& _world, ResT<RenderFrame> _frame, ResT<GraphicsSettings> _settings,
			QueryT<Entity, const ProbeVolumeComponent&> _volumes, ResMutT<TransformResource> _transforms,
			ResT<RaySceneResource> _rays, ResT<DirectionalLightResource> _directional,
			ResT<LocalLightResource> _local, ResT<SkyLightResource> _sky, ResT<SceneTargets> _targets,
			ResT<MeshDrawResource> _draws, ResT<LightResource> _light,
			ResMutT<DiffuseGiResource> _gi, ResMutT<GraphicsStatsResource> _stats)
		{
			FROST_PROFILER_SCOPE("DiffuseGiSystem::update", 0xff66aadd);
			_gi->ready = false;
			if (0 != _frame->width && 0 != _frame->height)
			{
				bgfx::setViewRect(kRenderPassGiLight, 0, 0, _frame->width, _frame->height);
				bgfx::setViewFrameBuffer(kRenderPassGiLight, _targets->indirect);
				bgfx::setViewClear(kRenderPassGiLight, BGFX_CLEAR_COLOR, 0);
				bgfx::touch(kRenderPassGiLight);
			}
			if (!_settings->diffuseGi || !_rays->ready || !bgfx::isValid(_gi->trace) ||
				0 == _frame->width || 0 == _frame->height)
			{
				destroyTargets(*_gi);
				return;
			}
			const ProbeVolumeComponent* volume = NULL;
			Entity entity;
			float model[16];
			_volumes.each([&](Entity _entity, const ProbeVolumeComponent& _volume)
			{
				if (NULL == volume && isVisible(_world, _entity) &&
					worldTransform(model, _world, _entity, *_transforms))
				{ volume = &_volume; entity = _entity; }
			});
			if (NULL == volume) { destroyTargets(*_gi); return; }
			if (_gi->volume != entity) { _gi->initialized = false; }
			_gi->volume = entity;
			if (!resize(*_gi, *volume, model)) { destroyTargets(*_gi); return; }
			const uint8_t current = _gi->current, previous = 1 - current;
			const float parameters[2][4] = {
				{ float(_gi->rayCount), _gi->maxDistance, clamp(volume->hysteresis, 0.0f, 0.995f), _gi->initialized ? 1.0f : 0.0f },
				{ clamp(volume->normalBias, 0.0f, 0.5f), clamp(volume->viewBias, 0.0f, 0.5f), max(0.0f, volume->intensity), 0 } };
			memCopy(_gi->settings, parameters, sizeof(parameters));
			memSet(_gi->sky, 0, sizeof(_gi->sky));
			bgfx::TextureHandle sky = _gi->blackSky;
			for (const auto& capture : _sky->captures)
			{
				if (!capture.captured || !bgfx::isValid(capture.diffuseEnvironment) ||
					max(capture.luminance.x, max(capture.luminance.y, capture.luminance.z)) <= 0.0f)
				{ continue; }
				sky = capture.diffuseEnvironment; store(_gi->sky, capture.luminance); break;
			}
			uploadLights(_world, *_gi, *_directional, *_local);

			bind(*_gi, previous);
			bgfx::setBuffer(0, _rays->buffer, bgfx::Access::Read);
			bgfx::setImage(1, _gi->data[current], 0, bgfx::Access::Write);
			bgfx::dispatch(kRenderPassGiRelocate, _gi->relocate, _gi->width, _gi->height);

			bind(*_gi, previous);
			bgfx::setBuffer(0, _rays->buffer, bgfx::Access::Read);
			bgfx::setBuffer(1, _gi->lights, bgfx::Access::Read);
			bgfx::setTexture(7, _gi->skySampler, sky);
			bgfx::setTexture(11, _gi->currentDataSampler, _gi->data[current]);
			bgfx::setImage(2, _gi->rays, 0, bgfx::Access::Write);
			bgfx::dispatch(kRenderPassGiTrace, _gi->trace,
				uint32_t(_gi->width) * (_gi->rayCount / 64), _gi->height);

			bind(*_gi, previous);
			bgfx::setTexture(0, _gi->raySampler, _gi->rays);
			bgfx::setTexture(11, _gi->currentDataSampler, _gi->data[current]);
			bgfx::setImage(1, _gi->irradiance[current], 0, bgfx::Access::Write);
			bgfx::setImage(2, _gi->distance[current], 0, bgfx::Access::Write);
			bgfx::setImage(3, _gi->skyIrradiance[current], 0, bgfx::Access::Write);
			bgfx::dispatch(kRenderPassGiBlend, _gi->blend, _gi->width, _gi->height);

			bgfx::setViewRect(kRenderPassGiLight, 0, 0, _frame->width, _frame->height);
			bgfx::setViewFrameBuffer(kRenderPassGiLight, _targets->indirect);
			bgfx::setViewClear(kRenderPassGiLight, BGFX_CLEAR_COLOR, 0);
			LightSystem::bindScene(*_frame, *_targets, *_light);
			bind(*_gi, current);
			fullscreenTriangle(*_draws);
			bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
			bgfx::submit(kRenderPassGiLight, _gi->lighting);

			_stats->giProbes = uint32_t(_gi->counts[0]) * _gi->counts[1] * _gi->counts[2];
			memCopy(_stats->giProbeCount, _gi->counts, sizeof(_gi->counts));
			_stats->giRays = _stats->giProbes * _gi->rayCount;
			_stats->giBytes = uint64_t(_gi->width) * _gi->height * (2 * (2 * 64 * 8 + 324 * 8 + 16))
				+ uint64_t(_gi->rayWidth) * _gi->rayHeight * 16 + uint64_t(_gi->lightCapacity) * 16;
			_gi->current = previous; _gi->initialized = _gi->ready = true;
		}
		static void shutdown(ResMutT<DiffuseGiResource> _gi)
		{
			destroyTargets(*_gi);
			const bgfx::ProgramHandle programs[] = { _gi->relocate, _gi->trace, _gi->blend,
				_gi->lighting };
			for (auto program : programs) { if (bgfx::isValid(program)) { bgfx::destroy(program); } }
			const bgfx::UniformHandle uniforms[] = { _gi->grid, _gi->worldUniform,
				_gi->inverseUniform, _gi->parameters, _gi->skyUniform, _gi->irradianceSampler, _gi->skyIrradianceSampler,
				_gi->distanceSampler, _gi->dataSampler, _gi->currentDataSampler,
				_gi->raySampler, _gi->skySampler, _gi->atlasUniform, _gi->spacingUniform };
			for (auto uniform : uniforms) { if (bgfx::isValid(uniform)) { bgfx::destroy(uniform); } }
			if (bgfx::isValid(_gi->lights)) { bgfx::destroy(_gi->lights); }
			if (bgfx::isValid(_gi->blackSky)) { bgfx::destroy(_gi->blackSky); }
		}
	};

} // namespace frost

#endif // FROST_GRAPHICS_PASS_DDGI_H
