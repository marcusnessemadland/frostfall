/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef FROST_GRAPHICS_PASS_DEBUG_H
#define FROST_GRAPHICS_PASS_DEBUG_H

#include "pass_ddgi.h"

namespace frost
{
	struct GraphicsDebugResource
	{
		bgfx::ProgramHandle program = BGFX_INVALID_HANDLE, budget = BGFX_INVALID_HANDLE;
		bgfx::ProgramHandle density = BGFX_INVALID_HANDLE, densityInstanced = BGFX_INVALID_HANDLE;
		bgfx::ProgramHandle rayProgram = BGFX_INVALID_HANDLE, probes = BGFX_INVALID_HANDLE, boundsProgram = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle parameters = BGFX_INVALID_HANDLE, gridSampler = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle directionalSampler = BGFX_INVALID_HANDLE, pointSampler = BGFX_INVALID_HANDLE, spotSampler = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle inverseViewProjection = BGFX_INVALID_HANDLE, probeParameters = BGFX_INVALID_HANDLE, boundsParameters = BGFX_INVALID_HANDLE;
		bgfx::VertexBufferHandle sphereVertices = BGFX_INVALID_HANDLE, boundsVertices = BGFX_INVALID_HANDLE;
		bgfx::IndexBufferHandle sphereIndices = BGFX_INVALID_HANDLE, boundsIndices = BGFX_INVALID_HANDLE;
		bgfx::DynamicVertexBufferHandle lights = BGFX_INVALID_HANDLE;
		bgfx::TextureHandle costs = BGFX_INVALID_HANDLE, vertices = BGFX_INVALID_HANDLE, rayOutput = BGFX_INVALID_HANDLE;
		bgfx::FrameBufferHandle densityTarget = BGFX_INVALID_HANDLE;
		std::vector<float> bounds, lightData;
		uint32_t lightCapacity = 0;
		uint16_t columns = 0, rows = 0, costWidth = 0, costHeight = 0, rayWidth = 0, rayHeight = 0;
	};

	struct GraphicsDebugSystem
	{
		static void destroyGrid(GraphicsDebugResource& _debug)
		{
			if (bgfx::isValid(_debug.densityTarget)) { bgfx::destroy(_debug.densityTarget); }
			if (bgfx::isValid(_debug.vertices)) { bgfx::destroy(_debug.vertices); }
			if (bgfx::isValid(_debug.costs)) { bgfx::destroy(_debug.costs); }
			_debug.densityTarget = BGFX_INVALID_HANDLE; _debug.vertices = _debug.costs = BGFX_INVALID_HANDLE;
		}
		static void startup(ResMutT<GraphicsDebugResource> _debug)
		{
			FROST_PROFILER_SCOPE("GraphicsDebugSystem::startup", 0xff66aadd);
			if (bgfx::getCaps()->limits.maxTextureSamplers < 13) { return; }
			const auto type = bgfx::getRendererType();
			_debug->program = createProgram("vs_deferred_light", "fs_debug_view");
			_debug->density = createProgram("vs_debug_density", "fs_debug_density");
			_debug->densityInstanced = createProgram("vs_debug_density_instanced", "fs_debug_density");
			_debug->probes = createProgram("vs_ddgi_probe", "fs_ddgi_probe");
			if (0 != (bgfx::getCaps()->supported & BGFX_CAPS_COMPUTE))
			{
				_debug->budget = bgfx::createProgram(bgfx::createEmbeddedShader(s_embeddedShaders, type, "cs_debug_budget"), true);
				_debug->rayProgram = bgfx::createProgram(bgfx::createEmbeddedShader(s_embeddedShaders, type, "cs_ray_debug"), true);
			}
			_debug->parameters = bgfx::createUniform("u_debugView", bgfx::UniformType::Vec4, 4);
			_debug->gridSampler = bgfx::createUniform("s_debugGrid", bgfx::UniformType::Sampler);
			_debug->directionalSampler = bgfx::createUniform("s_debugDirectional", bgfx::UniformType::Sampler);
			_debug->pointSampler = bgfx::createUniform("s_debugPoint", bgfx::UniformType::Sampler);
			_debug->spotSampler = bgfx::createUniform("s_debugSpot", bgfx::UniformType::Sampler);
			_debug->inverseViewProjection = bgfx::createUniform("u_rayInverseViewProjection", bgfx::UniformType::Mat4);
			_debug->probeParameters = bgfx::createUniform("u_debugProbe", bgfx::UniformType::Vec4);
			bgfx::setViewName(kRenderPassGiProbes, "DDGI Probe Visualization");
			bgfx::setViewName(kRenderPassDebugRays, "Debug Ray Normals");
			bgfx::setViewName(kRenderPassDebugDensity, "Debug Vertex Density");
			bgfx::setViewName(kRenderPassDebugBudget, "Debug Light and Shadow Budgets");
			bgfx::setViewName(kRenderPassDebugView, "Debug View");
			bgfx::setViewName(kRenderPassDebugVertices, "Debug Visible Vertices");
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
			_debug->sphereVertices = bgfx::createVertexBuffer(
				bgfx::copy(vertices.data(), uint32_t(vertices.size() * sizeof(Vec3))), layout);
			_debug->sphereIndices = bgfx::createIndexBuffer(
				bgfx::copy(indices.data(), uint32_t(indices.size() * sizeof(uint16_t))));
			bgfx::setName(_debug->sphereVertices, "DDGI probe spheres");
			bgfx::setName(_debug->sphereIndices, "DDGI probe spheres");

			bgfx::setViewName(kRenderPassBvh, "BVH Bounds");
			_debug->boundsProgram = createProgram("vs_bvh_debug", "fs_bvh_debug");
			_debug->boundsParameters = bgfx::createUniform("u_bvhDebug", bgfx::UniformType::Vec4);
			float corners[8][3];
			for (uint8_t corner = 0; corner < 8; ++corner)
			{
				corners[corner][0] = float(corner & 1);
				corners[corner][1] = float((corner >> 1) & 1);
				corners[corner][2] = float((corner >> 2) & 1);
			}
			const uint16_t edges[] = { 0,1, 2,3, 4,5, 6,7, 0,2, 1,3, 4,6, 5,7, 0,4, 1,5, 2,6, 3,7 };
			_debug->boundsVertices = bgfx::createVertexBuffer(bgfx::copy(corners, sizeof(corners)), layout);
			_debug->boundsIndices = bgfx::createIndexBuffer(bgfx::copy(edges, sizeof(edges)));
			bgfx::setName(_debug->boundsVertices, "BVH bounds corners");
			bgfx::setName(_debug->boundsIndices, "BVH bounds edges");
		}
		static void drawBounds(World& _world, ResT<RenderFrame> _frame, ResT<GraphicsDebugSettings> _settings,
			ResT<MeshRenderResource> _render, ResT<SceneTargets> _targets,
			ResMutT<GraphicsDebugResource> _debug, ResMutT<GraphicsStatsResource> _stats)
		{
			_stats->bvhDebugNodes = 0; _stats->bvhDebugEntity = UINT32_MAX;
			if (!_settings->bvhDebug || !bgfx::isValid(_debug->boundsProgram) ||
				0 == _frame->width || 0 == _frame->height) { return; }
			FROST_PROFILER_SCOPE("GraphicsDebugSystem::drawBounds", 0xff66aadd);
			_debug->bounds.clear();
			const auto append = [&](const Aabb& _bounds, uint32_t _depth, float _kind)
			{
				if (!visibleBounds(_bounds, _frame->frustum)) { return; }
				const float data[] = { _bounds.min.x, _bounds.min.y, _bounds.min.z,
					float(_depth) / 48.0f, _bounds.max.x, _bounds.max.y, _bounds.max.z, _kind };
				_debug->bounds.insert(_debug->bounds.end(), data, data + 8);
			};
			const auto collect = [&](const Bvh& _tree, const float* _model, float _kind)
			{
				if (_tree.nodes.empty()) { return; }
				struct Node { uint32_t index, depth; };
				Node stack[64] = {};
				uint32_t count = 1;
				while (count > 0)
				{
					const Node entry = stack[--count];
					const BvhNode& node = _tree.nodes[entry.index];
					if (0 != node.count || (!_settings->bvhDebugLeaves &&
						entry.depth >= _settings->bvhDebugDepth))
					{
						const Aabb bounds = NULL != _model ? transformBounds(node.bounds, _model) : node.bounds;
						append(bounds, entry.depth, _kind);
					}
					else
					{
						stack[count++] = { node.first + 1, entry.depth + 1 };
						stack[count++] = { node.first, entry.depth + 1 };
					}
				}
			};
			if (_settings->bvhDebugMesh)
			{
				uint32_t selected = uint32_t(_settings->bvhDebugEntity);
				if (_settings->bvhDebugEntity < 0)
				{
					GraphicsRay ray; ray.origin = _frame->position; ray.cullBackFaces = false;
					ray.direction = { _frame->cameraDirection[0], _frame->cameraDirection[1],
						_frame->cameraDirection[2] };
					GraphicsHit hit;
					if (raycast(_world, ray, hit)) { selected = hit.entity.idx; }
				}
				for (uint32_t ii = 0; ii < _render->count; ++ii)
				{
					const MeshRenderItem& item = *_render->items.getPtr(ii);
					if (item.entity.idx != selected) { continue; }
					collect(item.mesh->geometry->rays.tree, item.model, 2.0f);
					_stats->bvhDebugEntity = selected;
					break;
				}
			}
			else if (_settings->bvhDebugInstances)
			{
				for (uint32_t ii = 0; ii < _render->count; ++ii)
				{
					const MeshRenderItem& item = *_render->items.getPtr(ii);
					append(item.bounds, 0, item.instance.isStatic ? 0.0f : 1.0f);
				}
			}
			else
			{
				collect(_render->trees[0], NULL, 0.0f);
				collect(_render->trees[1], NULL, 1.0f);
			}
			bgfx::setViewRect(kRenderPassBvh, 0, 0, _frame->width, _frame->height);
			bgfx::setViewFrameBuffer(kRenderPassBvh, _targets->lighting);
			bgfx::setViewClear(kRenderPassBvh, BGFX_CLEAR_NONE);
			bgfx::setViewTransform(kRenderPassBvh, _frame->view, _frame->projection);
			const uint32_t total = uint32_t(_debug->bounds.size() / 8);
			uint32_t begin = 0;
			while (begin < total)
			{
				const uint32_t count = bgfx::getAvailInstanceDataBuffer(total - begin, 32);
				if (0 == count) { break; }
				bgfx::InstanceDataBuffer instances;
				bgfx::allocInstanceDataBuffer(&instances, count, 32);
				memCopy(instances.data, _debug->bounds.data() + begin * 8, count * 32);
				const float parameters[] = { 1.0f / max(_frame->exposure, 0.0001f), 0, 0, 0 };
				bgfx::setUniform(_debug->boundsParameters, parameters);
				bgfx::setVertexBuffer(0, _debug->boundsVertices);
				bgfx::setIndexBuffer(_debug->boundsIndices);
				bgfx::setInstanceDataBuffer(&instances);
				bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_PT_LINES |
					(_settings->bvhDebugXray ? 0 : BGFX_STATE_DEPTH_TEST_LEQUAL));
				bgfx::submit(kRenderPassBvh, _debug->boundsProgram);
				begin += count;
			}
			_stats->bvhDebugNodes = begin;
		}

		static void drawProbes(World& _world, ResT<RenderFrame> _frame, ResT<SceneTargets> _targets,
			ResT<DiffuseGiResource> _gi, ResMutT<GraphicsDebugResource> _debug)
		{
			const auto* volume = _world.get<ProbeVolumeComponent>(_gi->volume);
			const uint8_t current = 1 - _gi->current;
			const float parameters[] = { volume ? clamp(volume->probeRadius, .01f, 2.0f) : .1f,
				1.0f / max(_frame->exposure, .0001f), volume && volume->showInactive ? 1.0f : 0.0f,
				volume ? float(volume->probeView) : 0.0f };
			if (_gi->ready && volume && volume->showProbes && bgfx::isValid(_debug->probes))
			{
				bgfx::setViewRect(kRenderPassGiProbes, 0, 0, _frame->width, _frame->height);
				bgfx::setViewFrameBuffer(kRenderPassGiProbes, _targets->debug);
				bgfx::setViewClear(kRenderPassGiProbes, BGFX_CLEAR_NONE);
				bgfx::setViewTransform(kRenderPassGiProbes, _frame->view, _frame->projection);
				uint32_t begin = 0;
				const uint32_t end = uint32_t(_gi->counts[0]) * _gi->counts[1] * _gi->counts[2];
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
					DiffuseGiSystem::bind(*_gi, current);
					bgfx::setUniform(_debug->probeParameters, parameters);
					bgfx::setVertexBuffer(0, _debug->sphereVertices);
					bgfx::setIndexBuffer(_debug->sphereIndices);
					bgfx::setInstanceDataBuffer(&instances);
					bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z |
						BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_CULL_CCW);
					bgfx::submit(kRenderPassGiProbes, _debug->probes);
					begin += count;
				}
			}

		}
		static void drawRays(const RenderFrame& _frame, const RaySceneResource& _rays, GraphicsDebugResource& _debug)
		{
			if (!_rays.ready || !bgfx::isValid(_debug.rayProgram)) { return; }
			if (_debug.rayWidth != _frame.width || _debug.rayHeight != _frame.height)
			{
				if (bgfx::isValid(_debug.rayOutput)) { bgfx::destroy(_debug.rayOutput); }
				_debug.rayWidth = _frame.width; _debug.rayHeight = _frame.height;
				_debug.rayOutput = bgfx::createTexture2D(_frame.width, _frame.height, false, 1, bgfx::TextureFormat::RGBA8,
					BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
				bgfx::setName(_debug.rayOutput, "Debug ray normals");
			}
			const float parameters[] = { float(_frame.width), float(_frame.height),
				bgfx::getCaps()->homogeneousDepth ? -1.0f : 0.0f, bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f };
			bgfx::setUniform(_rays.parameters, parameters);
			bgfx::setUniform(_debug.inverseViewProjection, _frame.inverseViewProjection);
			bgfx::setBuffer(0, _rays.buffer, bgfx::Access::Read);
			bgfx::setImage(1, _debug.rayOutput, 0, bgfx::Access::Write);
			bgfx::dispatch(kRenderPassDebugRays, _debug.rayProgram, (_frame.width + 7) / 8, (_frame.height + 7) / 8);
		}
		static void uploadLights(World& _world, GraphicsDebugResource& _debug,
			const DirectionalLightResource& _directional, const DirectionalShadowResource& _shadowSettings,
			const DirectionalShadowTargets& _shadows, const LocalLightResource& _local)
		{
			_debug.lightData.assign(4, 0.0f);
			for (const auto& light : _directional.lights)
			{
				if (!isVisible(_world, light.entity) || light.component.intensity <= 0) { continue; }
				_debug.lightData[0] += 1;
				if (_shadows.active && light.entity == _shadowSettings.light) { _debug.lightData[1] = 36; }
			}
			_debug.lightData[3] = _shadowSettings.blend;
			for (uint32_t ii = 0; ii < _local.count; ++ii)
			{
				const LocalLight& light = *_local.lights.getPtr(ii);
				const auto& p = light.parameters;
				if (!light.visible || max(p.colorType[0], max(p.colorType[1], p.colorType[2])) <= 0) { continue; }
				_debug.lightData.insert(_debug.lightData.end(), p.positionRange, p.positionRange + 4);
				_debug.lightData.insert(_debug.lightData.end(), p.directionCone, p.directionCone + 4);
				const float samples = light.castShadows && light.slot >= 0 && p.shape[3] > .5f ? (p.shape[3] > 2.5f ? 32.0f : 16.0f) : 0.0f;
				const float cost[] = { p.colorType[3], samples, p.shape[2], 0 };
				_debug.lightData.insert(_debug.lightData.end(), cost, cost + 4);
				_debug.lightData[2] += 1;
			}
			const uint32_t count = uint32_t(_debug.lightData.size() / 4);
			if (count > _debug.lightCapacity)
			{
				if (bgfx::isValid(_debug.lights)) { bgfx::destroy(_debug.lights); }
				_debug.lightCapacity = max(count, max(32u, _debug.lightCapacity * 2));
				bgfx::VertexLayout layout; layout.begin().add(bgfx::Attrib::Position, 4, bgfx::AttribType::Float).end();
				_debug.lights = bgfx::createDynamicVertexBuffer(_debug.lightCapacity, layout, BGFX_BUFFER_COMPUTE_READ);
			}
			bgfx::update(_debug.lights, 0, bgfx::copy(_debug.lightData.data(), count * 16));
		}
		static void update(World& _world, ResT<RenderFrame> _frame, ResT<GraphicsSettings> _settings,
			ResT<GraphicsDebugSettings> _options, ResT<MeshRenderResource> _render, ResMutT<MeshDrawResource> _draws,
			ResT<SceneTargets> _targets, ResT<LightResource> _light, ResT<DirectionalLightResource> _directional,
			ResT<DirectionalShadowResource> _shadowSettings, ResT<DirectionalShadowTargets> _shadows,
			ResT<LocalLightResource> _local, ResT<LocalShadowTargets> _localShadows, ResT<RaySceneResource> _rays,
			ResT<DiffuseGiResource> _gi, ResMutT<GraphicsDebugResource> _debug, ResMutT<GraphicsStatsResource> _stats)
		{
			FROST_PROFILER_SCOPE("GraphicsDebugSystem::update", 0xff66aadd);
			if (0 == _frame->width || 0 == _frame->height || !bgfx::isValid(_debug->program)) { return; }
			drawProbes(_world, _frame, _targets, _gi, _debug);
			drawBounds(_world, _frame, _options, _render, _targets, _debug, _stats);
			const auto view = _options->view;
			if (view == GraphicsDebugView::Lit) { return; }
			const bool budget = view >= GraphicsDebugView::LightBudget && view <= GraphicsDebugView::VertexBudget;
			const uint32_t columns = (_frame->width + 31) / 32, rows = (_frame->height + 31) / 32;
			const uint16_t costWidth = uint16_t(view == GraphicsDebugView::ShadowBudget ? _frame->width : columns);
			const uint16_t costHeight = uint16_t(view == GraphicsDebugView::ShadowBudget ? _frame->height : rows);
			if (budget && (_debug->columns != columns || _debug->rows != rows || _debug->costWidth != costWidth || _debug->costHeight != costHeight || !bgfx::isValid(_debug->costs)))
			{
				destroyGrid(*_debug); _debug->columns = uint16_t(columns); _debug->rows = uint16_t(rows);
				_debug->costWidth = costWidth; _debug->costHeight = costHeight;
				const uint64_t flags = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
				_debug->costs = bgfx::createTexture2D(costWidth, costHeight, false, 1, bgfx::TextureFormat::RGBA32F, flags | BGFX_TEXTURE_COMPUTE_WRITE);
				_debug->vertices = bgfx::createTexture2D(uint16_t(columns), uint16_t(rows), false, 1, bgfx::TextureFormat::R32F, flags | BGFX_TEXTURE_RT);
				_debug->densityTarget = bgfx::createFrameBuffer(1, &_debug->vertices, false);
				bgfx::setName(_debug->costs, "Debug light overlap and shadow work"); bgfx::setName(_debug->vertices, "Debug projected vertices per tile");
			}
			float parameters[4][4] = {
				{ float(view), float(_frame->width), float(_frame->height), _frame->exposure },
				{ float(max(1u, _options->lightBudget)), float(max(1u, _options->shadowBudget)), float(max(1u, _options->vertexBudget)), float(_options->shadowLayer) },
				{ float(min(uint32_t(_options->shadowFace), 5u)), 0, _rays->ready ? 1.0f : 0.0f, 0 },
				{ view == GraphicsDebugView::LinearDepth ? max(.1f, _options->depthRange) : _shadowSettings->distance, _shadows->splits[0], _shadows->splits[1], _shadows->splits[2] } };
			MeshPass vertexPass;
			if (view == GraphicsDebugView::VertexBudget)
			{
				bgfx::setViewRect(kRenderPassDebugDensity, 0, 0, uint16_t(columns), uint16_t(rows));
				bgfx::setViewFrameBuffer(kRenderPassDebugDensity, _debug->densityTarget);
				bgfx::setViewClear(kRenderPassDebugDensity, BGFX_CLEAR_COLOR, 0);
				bgfx::setViewTransform(kRenderPassDebugDensity, _frame->view, _frame->projection);
				bgfx::touch(kRenderPassDebugDensity);
				MeshPass& pass = vertexPass; pass.view = kRenderPassDebugDensity; pass.indexed = pass.materials = false;
				pass.programs[0] = _debug->density; pass.instancedPrograms[0] = _debug->densityInstanced;
				pass.state = BGFX_STATE_WRITE_R | BGFX_STATE_BLEND_ADD | BGFX_STATE_PT_POINTS | BGFX_STATE_POINT_SIZE(1);
				MeshView camera; camera.frustum = _frame->frustum; MeshPassStats stats;
				gatherMeshes(*_render, *_draws, pass, &camera, 1, *_settings, stats);
				if (_draws->count > 0)
				{
					bgfx::setUniform(_debug->parameters, parameters, 4);
					submitMeshes(*_draws, s_materialContext->uniforms, pass, *_settings, stats);
				}
			}
			else if (budget && bgfx::isValid(_debug->budget))
			{
				uploadLights(_world, *_debug, *_directional, *_shadowSettings, *_shadows, *_local);
				LightSystem::bindScene(*_frame, *_targets, *_light);
				bgfx::setUniform(_debug->parameters, parameters, 4); bgfx::setUniform(_shadows->u_sceneView, _frame->view);
				bgfx::setBuffer(1, _debug->lights, bgfx::Access::Read); bgfx::setImage(2, _debug->costs, 0, bgfx::Access::Write);
				bgfx::dispatch(kRenderPassDebugBudget, _debug->budget, columns, rows);
			}
			if (view == GraphicsDebugView::RayNormals) { drawRays(*_frame, *_rays, *_debug); }
			const uint16_t layers = view == GraphicsDebugView::PointShadow ? _localShadows->points : _localShadows->spots;
			parameters[1][3] = float(min(uint32_t(_options->shadowLayer), uint32_t(max(uint16_t(1), layers)) - 1));
			parameters[2][1] = view == GraphicsDebugView::DirectionalShadow && _shadows->active ? 1.0f : 0.0f;
			if ((view == GraphicsDebugView::PointShadow || view == GraphicsDebugView::SpotShadow) && layers > 0)
			{
				const int16_t slot = int16_t(parameters[1][3]) + (view == GraphicsDebugView::SpotShadow ? _localShadows->points : 0);
				for (uint32_t ii = 0; ii < _local->count; ++ii)
				{
					const LocalLight& light = *_local->lights.getPtr(ii);
					const uint32_t flags = uint32_t(light.parameters.shape[3]);
					if (light.slot == slot && 0 != (flags & (_options->staticShadows ? 1u : 2u)))
					{ parameters[2][1] = 1.0f; break; }
				}
			}
			bgfx::setViewRect(kRenderPassDebugView, 0, 0, _frame->width, _frame->height);
			bgfx::setViewFrameBuffer(kRenderPassDebugView, _targets->lighting); bgfx::setViewClear(kRenderPassDebugView, BGFX_CLEAR_NONE);
			LightSystem::bindScene(*_frame, *_targets, *_light);
			bgfx::setTexture(5, _light->directDiffuse, _targets->light[LightingBuffer::DirectDiffuse]);
			bgfx::setTexture(6, _light->directSpecular, _targets->light[LightingBuffer::DirectSpecular]);
			bgfx::setTexture(7, _light->skyDiffuse, _targets->light[LightingBuffer::SkyDiffuse]);
			bgfx::setTexture(8, _light->indirectDiffuse, _targets->light[LightingBuffer::IndirectDiffuse]);
			const bgfx::TextureHandle grid = view == GraphicsDebugView::RayNormals ? _debug->rayOutput
				: (view == GraphicsDebugView::VertexBudget ? _debug->vertices : _debug->costs);
			bgfx::setTexture(9, _debug->gridSampler, bgfx::isValid(grid) ? grid : _targets->textures[GBuffer::NormalCoverage],
				view == GraphicsDebugView::VertexBudget ? uint32_t(BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP) : UINT32_MAX);
			const uint32_t point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
			bgfx::setTexture(10, _debug->directionalSampler, _shadows->atlas, point);
			bgfx::setTexture(11, _debug->pointSampler, _options->staticShadows ? _localShadows->staticPoint : _localShadows->point);
			bgfx::setTexture(12, _debug->spotSampler, _options->staticShadows ? _localShadows->staticSpot : _localShadows->spot);
			bgfx::setUniform(_debug->parameters, parameters, 4); fullscreenTriangle(*_draws);
			bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_ALPHA); bgfx::submit(kRenderPassDebugView, _debug->program);
			if (view == GraphicsDebugView::VertexBudget && _draws->count > 0)
			{
				bgfx::setViewRect(kRenderPassDebugVertices, 0, 0, _frame->width, _frame->height);
				bgfx::setViewFrameBuffer(kRenderPassDebugVertices, _targets->lighting);
				bgfx::setViewClear(kRenderPassDebugVertices, BGFX_CLEAR_NONE);
				bgfx::setViewTransform(kRenderPassDebugVertices, _frame->view, _frame->projection);
				parameters[2][3] = 1.0f; bgfx::setUniform(_debug->parameters, parameters, 4);
				vertexPass.view = kRenderPassDebugVertices;
				vertexPass.state = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_PT_POINTS | BGFX_STATE_POINT_SIZE(1);
				MeshPassStats stats;
				submitMeshes(*_draws, s_materialContext->uniforms, vertexPass, *_settings, stats);
			}
		}
		static void shutdown(ResMutT<GraphicsDebugResource> _debug)
		{
			FROST_PROFILER_SCOPE("GraphicsDebugSystem::shutdown", 0xff66aadd);
			destroyGrid(*_debug);
			if (bgfx::isValid(_debug->rayOutput)) { bgfx::destroy(_debug->rayOutput); }
			if (bgfx::isValid(_debug->lights)) { bgfx::destroy(_debug->lights); }
			if (bgfx::isValid(_debug->sphereVertices)) { bgfx::destroy(_debug->sphereVertices); }
			if (bgfx::isValid(_debug->sphereIndices)) { bgfx::destroy(_debug->sphereIndices); }
			if (bgfx::isValid(_debug->boundsVertices)) { bgfx::destroy(_debug->boundsVertices); }
			if (bgfx::isValid(_debug->boundsIndices)) { bgfx::destroy(_debug->boundsIndices); }
			const bgfx::ProgramHandle programs[] = { _debug->program, _debug->budget, _debug->density, _debug->densityInstanced, _debug->rayProgram, _debug->probes, _debug->boundsProgram };
			for (auto program : programs) { if (bgfx::isValid(program)) { bgfx::destroy(program); } }
			const bgfx::UniformHandle uniforms[] = { _debug->parameters, _debug->gridSampler, _debug->directionalSampler, _debug->pointSampler, _debug->spotSampler, _debug->inverseViewProjection, _debug->probeParameters, _debug->boundsParameters };
			for (auto uniform : uniforms) { if (bgfx::isValid(uniform)) { bgfx::destroy(uniform); } }
		}
	};
} // namespace frost
#endif // FROST_GRAPHICS_PASS_DEBUG_H
