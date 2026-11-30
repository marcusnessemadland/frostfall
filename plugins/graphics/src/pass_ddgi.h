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
		bgfx::ProgramHandle probes = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle grid = BGFX_INVALID_HANDLE, originsUniform = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle previousUniform = BGFX_INVALID_HANDLE, parameters = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle skyUniform = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle atlasUniform = BGFX_INVALID_HANDLE, centersUniform = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle irradianceSampler = BGFX_INVALID_HANDLE, distanceSampler = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle dataSampler = BGFX_INVALID_HANDLE, currentDataSampler = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle raySampler = BGFX_INVALID_HANDLE, skySampler = BGFX_INVALID_HANDLE;
		bgfx::TextureHandle irradiance[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::TextureHandle distance[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::TextureHandle data[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::TextureHandle rays = BGFX_INVALID_HANDLE, blackSky = BGFX_INVALID_HANDLE;
		bgfx::DynamicVertexBufferHandle lights = BGFX_INVALID_HANDLE;
		bgfx::VertexBufferHandle sphereVertices = BGFX_INVALID_HANDLE;
		bgfx::IndexBufferHandle sphereIndices = BGFX_INVALID_HANDLE;
		std::vector<float> lightData;
		float origins[4][4] = {}, previous[4][4] = {}, settings[3][4] = {}, sky[4] = {};
		float centers[2][4] = {};
		float spacing = 0, scale = 0, maxDistance = 0;
		uint32_t lightCapacity = 0;
		uint16_t counts[3] = {}, rayCount = 0, width = 0, height = 0;
		uint16_t rayColumns = 0, rayWidth = 0, rayHeight = 0;
		uint8_t cascades = 0, current = 0;
		bool initialized = false, ready = false;
	};

	struct DiffuseGiSystem
	{
		static void destroyTargets(DiffuseGiResource& _gi)
		{
			for (uint8_t ii = 0; ii < 2; ++ii)
			{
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
			if (0 == (caps->supported & BGFX_CAPS_COMPUTE) || caps->limits.maxComputeBindings < 3 ||
				caps->limits.maxTextureSamplers < 12) { return; }
			const auto type = bgfx::getRendererType();
			_gi->relocate = bgfx::createProgram(
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "cs_ddgi_relocate"), true);
			_gi->trace = bgfx::createProgram(
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "cs_ddgi_trace"), true);
			_gi->blend = bgfx::createProgram(
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "cs_ddgi_blend"), true);
			_gi->lighting = createProgram("vs_deferred_light", "fs_ddgi");
			_gi->probes = createProgram("vs_ddgi_probe", "fs_ddgi_probe");
			_gi->grid = bgfx::createUniform("u_giGrid", bgfx::UniformType::Vec4);
			_gi->originsUniform = bgfx::createUniform("u_giOrigins", bgfx::UniformType::Vec4, 4);
			_gi->previousUniform = bgfx::createUniform("u_giPrevious", bgfx::UniformType::Vec4, 4);
			_gi->parameters = bgfx::createUniform("u_giParameters", bgfx::UniformType::Vec4, 3);
			_gi->skyUniform = bgfx::createUniform("u_giSky", bgfx::UniformType::Vec4);
			_gi->atlasUniform = bgfx::createUniform("u_giAtlas", bgfx::UniformType::Vec4);
			_gi->centersUniform = bgfx::createUniform("u_giCenters", bgfx::UniformType::Vec4, 2);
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

			std::vector<Vec3> vertices;
			std::vector<uint16_t> indices;
			for (uint16_t y = 0; y <= 8; ++y)
			{
				const float latitude = kPi * float(y) / 8.0f;
				for (uint16_t x = 0; x <= 12; ++x)
				{
					const float longitude = kPi * float(x) / 6.0f;
					vertices.push_back({ sin(latitude) * cos(longitude), cos(latitude),
						sin(latitude) * sin(longitude) });
					if (y < 8 && x < 12)
					{
						const uint16_t a = y * 13 + x, b = a + 13;
						const uint16_t triangle[] = { a, uint16_t(a + 1), b,
							uint16_t(a + 1), uint16_t(b + 1), b };
						indices.insert(indices.end(), triangle, triangle + 6);
					}
				}
			}
			bgfx::VertexLayout layout;
			layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).end();
			_gi->sphereVertices = bgfx::createVertexBuffer(
				bgfx::copy(vertices.data(), uint32_t(vertices.size() * sizeof(Vec3))), layout);
			_gi->sphereIndices = bgfx::createIndexBuffer(
				bgfx::copy(indices.data(), uint32_t(indices.size() * sizeof(uint16_t))));
			bgfx::setName(_gi->sphereVertices, "DDGI probe spheres");
			bgfx::setName(_gi->sphereIndices, "DDGI probe spheres");
			bgfx::setViewName(kRenderPassGiRelocate, "DDGI Probe Relocation");
			bgfx::setViewName(kRenderPassGiTrace, "DDGI Trace and Shade");
			bgfx::setViewName(kRenderPassGiBlend, "DDGI Irradiance and Visibility");
			bgfx::setViewName(kRenderPassGiLight, "DDGI Diffuse Lighting");
			bgfx::setViewName(kRenderPassGiProbes, "DDGI Probe Visualization");
		}
		static bool resize(DiffuseGiResource& _gi, const GraphicsSettings& _settings)
		{
			const uint32_t limit = bgfx::getCaps()->limits.maxTextureSize;
			const uint8_t cascades = uint8_t(clamp(uint32_t(_settings.giCascades), 1u, 4u));
			const uint16_t rays = uint16_t(clamp((uint32_t(_settings.giRays) + 63) / 64, 1u, 8u) * 64);
			const uint32_t horizontal = min(48u, uint32_t(sqrt(float(limit / 18))));
			uint16_t counts[] = { uint16_t(clamp(uint32_t(_settings.giProbeCount[0]), 4u, horizontal)),
				uint16_t(clamp(uint32_t(_settings.giProbeCount[1]), 4u, 48u)),
				uint16_t(clamp(uint32_t(_settings.giProbeCount[2]), 4u, horizontal)) };
			counts[1] = uint16_t(min(uint32_t(counts[1]),
				limit * (limit / rays) / (uint32_t(counts[0]) * counts[2] * cascades)));
			if (counts[1] < 2) { return false; }
			const float spacing = clamp(_settings.giSpacing, 0.1f, 100.0f);
			const float scale = clamp(_settings.giCascadeScale, 2.0f, 4.0f);
			const float maxDistance = clamp(_settings.giMaxDistance, 1.0f, 10000.0f);
			if (_gi.spacing != spacing || _gi.scale != scale || _gi.maxDistance != maxDistance)
			{ _gi.initialized = false; }
			_gi.spacing = spacing; _gi.scale = scale; _gi.maxDistance = maxDistance;
			if (_gi.cascades == cascades && _gi.rayCount == rays &&
				0 == memCmp(_gi.counts, counts, sizeof(counts)) && bgfx::isValid(_gi.rays))
			{ return true; }
			destroyTargets(_gi);
			_gi.cascades = cascades; _gi.rayCount = rays;
			memCopy(_gi.counts, counts, sizeof(counts));
			_gi.width = counts[0] * counts[2]; _gi.height = counts[1] * cascades;
			const uint64_t flags = BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_U_CLAMP |
				BGFX_SAMPLER_V_CLAMP;
			for (uint8_t ii = 0; ii < 2; ++ii)
			{
				_gi.irradiance[ii] = bgfx::createTexture2D(_gi.width * 8, _gi.height * 8, false,
					1, bgfx::TextureFormat::RGBA16F, flags);
				_gi.distance[ii] = bgfx::createTexture2D(_gi.width * 18, _gi.height * 18, false,
					1, bgfx::TextureFormat::RGBA32F, flags);
				_gi.data[ii] = bgfx::createTexture2D(_gi.width, _gi.height, false, 1,
					bgfx::TextureFormat::RGBA32F, flags | BGFX_SAMPLER_POINT);
				bgfx::setName(_gi.irradiance[ii], "DDGI irradiance with octahedral borders");
				bgfx::setName(_gi.distance[ii], "DDGI normalized distance moments with borders");
				bgfx::setName(_gi.data[ii], "DDGI relocated probe positions and validity");
			}
			const uint32_t probes = uint32_t(_gi.width) * _gi.height;
			_gi.rayColumns = uint16_t(min(probes, limit / rays));
			_gi.rayWidth = _gi.rayColumns * rays;
			_gi.rayHeight = uint16_t((probes + _gi.rayColumns - 1) / _gi.rayColumns);
			_gi.rays = bgfx::createTexture2D(_gi.rayWidth, _gi.rayHeight, false, 1,
				bgfx::TextureFormat::RGBA32F, flags | BGFX_SAMPLER_POINT);
			bgfx::setName(_gi.rays, "DDGI ray radiance and signed distance");
			return bgfx::isValid(_gi.rays) && bgfx::isValid(_gi.irradiance[0]) &&
				bgfx::isValid(_gi.distance[0]) && bgfx::isValid(_gi.data[0]) &&
				bgfx::isValid(_gi.irradiance[1]) && bgfx::isValid(_gi.distance[1]) &&
				bgfx::isValid(_gi.data[1]);
		}
		static void bind(const DiffuseGiResource& _gi, uint8_t _index)
		{
			const float grid[] = { float(_gi.counts[0]), float(_gi.counts[1]),
				float(_gi.counts[2]), float(_gi.cascades) };
			bgfx::setUniform(_gi.grid, grid);
			bgfx::setUniform(_gi.originsUniform, _gi.origins, 4);
			bgfx::setUniform(_gi.previousUniform, _gi.previous, 4);
			bgfx::setUniform(_gi.parameters, _gi.settings, 3);
			bgfx::setUniform(_gi.skyUniform, _gi.sky);
			const float atlas[] = { float(_gi.rayColumns), float(_gi.rayWidth), float(_gi.rayHeight), 0 };
			bgfx::setUniform(_gi.atlasUniform, atlas);
			bgfx::setUniform(_gi.centersUniform, _gi.centers, 2);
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
			ResT<RaySceneResource> _rays, ResT<DirectionalLightResource> _directional,
			ResT<LocalLightResource> _local, ResT<SkyLightResource> _sky, ResT<SceneTargets> _targets,
			ResT<MeshDrawResource> _draws, ResT<LightResource> _light,
			ResMutT<DiffuseGiResource> _gi, ResMutT<GraphicsStatsResource> _stats)
		{
			FROST_PROFILER_SCOPE("DiffuseGiSystem::update", 0xff66aadd);
			_gi->ready = false;
			if (!_settings->diffuseGi || !_rays->ready || !bgfx::isValid(_gi->trace) ||
				0 == _frame->width || 0 == _frame->height)
			{
				_gi->initialized = false;
				return;
			}
			if (!resize(*_gi, *_settings)) { return; }
			const uint8_t current = _gi->current, previous = 1 - current;
			store(_gi->centers[0], _frame->position);
			_gi->centers[0][3] = clamp(_settings->giCascadeBlend, 0.5f, 4.0f);
			float spacing = _gi->spacing;
			for (uint8_t cascade = 0; cascade < _gi->cascades; ++cascade)
			{
				for (uint8_t axis = 0; axis < 3; ++axis)
				{
					const float camera = _frame->cameraPosition[axis];
					_gi->origins[cascade][axis] =
						(floor(camera / spacing) - float(_gi->counts[axis] / 2)) * spacing;
				}
				_gi->origins[cascade][3] = spacing;
				spacing *= _gi->scale;
			}
			const float parameters[3][4] = {
				{ float(_gi->rayCount), _gi->maxDistance,
					clamp(_settings->giHysteresis, 0.0f, 0.995f), _gi->initialized ? 1.0f : 0.0f },
				{ clamp(_settings->giNormalBias, 0.0f, 0.5f),
					clamp(_settings->giViewBias, 0.0f, 0.5f), max(0.0f, _settings->giIntensity),
					float(_settings->giDebugMode) },
				{ clamp(_settings->giProbeRadius, 0.01f, 2.0f),
					1.0f / max(_frame->exposure, 0.0001f), _settings->giShowInactive ? 1.0f : 0.0f, 4 } };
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
			bgfx::dispatch(kRenderPassGiBlend, _gi->blend, _gi->width, _gi->height);

			bgfx::setViewRect(kRenderPassGiLight, 0, 0, _frame->width, _frame->height);
			bgfx::setViewFrameBuffer(kRenderPassGiLight, _targets->lighting);
			bgfx::setViewClear(kRenderPassGiLight, BGFX_CLEAR_NONE);
			LightSystem::bindScene(*_frame, *_targets, *_light);
			bind(*_gi, current);
			fullscreenTriangle(*_draws);
			bgfx::setState(BGFX_STATE_WRITE_RGB |
				(_settings->giIndirectOnly ? 0 : BGFX_STATE_BLEND_ADD));
			bgfx::submit(kRenderPassGiLight, _gi->lighting);

			if (_settings->giProbes && bgfx::isValid(_gi->probes))
			{
				bgfx::setViewRect(kRenderPassGiProbes, 0, 0, _frame->width, _frame->height);
				bgfx::setViewFrameBuffer(kRenderPassGiProbes, _targets->debug);
				bgfx::setViewClear(kRenderPassGiProbes, BGFX_CLEAR_NONE);
				bgfx::setViewTransform(kRenderPassGiProbes, _frame->view, _frame->projection);
				const int32_t selected = _settings->giDebugCascade;
				const uint32_t layer = uint32_t(_gi->width) * _gi->counts[1];
				uint32_t begin = selected >= 0 ? min(uint32_t(selected), uint32_t(_gi->cascades)) * layer : 0;
				const uint32_t end = selected >= 0 ? min(begin + layer, layer * _gi->cascades)
					: layer * _gi->cascades;
				while (begin < end)
				{
					const uint32_t count = bgfx::getAvailInstanceDataBuffer(end - begin, 16);
					if (0 == count) { break; }
					bgfx::InstanceDataBuffer instances;
					bgfx::allocInstanceDataBuffer(&instances, count, 16);
					for (uint32_t ii = 0; ii < count; ++ii)
					{
						const float instance[] = { float((begin + ii) % _gi->width),
							float((begin + ii) / _gi->width), 0, 0 };
						memCopy(instances.data + ii * 16, instance, sizeof(instance));
					}
					bind(*_gi, current);
					bgfx::setVertexBuffer(0, _gi->sphereVertices);
					bgfx::setIndexBuffer(_gi->sphereIndices);
					bgfx::setInstanceDataBuffer(&instances);
					bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z |
						BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_CULL_CCW);
					bgfx::submit(kRenderPassGiProbes, _gi->probes);
					begin += count;
				}
			}
			_stats->giProbes = uint32_t(_gi->width) * _gi->height;
			memCopy(_stats->giProbeCount, _gi->counts, sizeof(_gi->counts));
			_stats->giRays = _stats->giProbes * _gi->rayCount;
			_stats->giBytes = uint64_t(_stats->giProbes) * (2 * (64 * 8 + 324 * 16 + 16))
				+ uint64_t(_gi->rayWidth) * _gi->rayHeight * 16 + uint64_t(_gi->lightCapacity) * 16;
			memCopy(_gi->previous, _gi->origins, sizeof(_gi->origins));
			memCopy(_gi->centers[1], _gi->centers[0], sizeof(_gi->centers[0]));
			_gi->current = previous; _gi->initialized = _gi->ready = true;
		}
		static void shutdown(ResMutT<DiffuseGiResource> _gi)
		{
			destroyTargets(*_gi);
			const bgfx::ProgramHandle programs[] = { _gi->relocate, _gi->trace, _gi->blend,
				_gi->lighting, _gi->probes };
			for (auto program : programs) { if (bgfx::isValid(program)) { bgfx::destroy(program); } }
			const bgfx::UniformHandle uniforms[] = { _gi->grid, _gi->originsUniform,
				_gi->previousUniform, _gi->parameters, _gi->skyUniform, _gi->irradianceSampler,
				_gi->distanceSampler, _gi->dataSampler, _gi->currentDataSampler,
				_gi->raySampler, _gi->skySampler, _gi->atlasUniform, _gi->centersUniform };
			for (auto uniform : uniforms) { if (bgfx::isValid(uniform)) { bgfx::destroy(uniform); } }
			if (bgfx::isValid(_gi->lights)) { bgfx::destroy(_gi->lights); }
			if (bgfx::isValid(_gi->sphereVertices)) { bgfx::destroy(_gi->sphereVertices); }
			if (bgfx::isValid(_gi->sphereIndices)) { bgfx::destroy(_gi->sphereIndices); }
			if (bgfx::isValid(_gi->blackSky)) { bgfx::destroy(_gi->blackSky); }
		}
	};

} // namespace frost

#endif // FROST_GRAPHICS_PASS_DDGI_H
