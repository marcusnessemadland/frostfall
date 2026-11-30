/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_GRAPHICS_PASS_SHADOWS_H
#define FROST_GRAPHICS_PASS_SHADOWS_H

#include <frost/profiler.h>
#include "graphics_p.h"

namespace frost
{

	struct DirectionalShadowDraw
	{
		const DirectionalShadowTargets* shadows;
		static void bind(const void* _data, uint8_t _cascade)
		{
			const DirectionalShadowTargets& shadows = *static_cast<const DirectionalShadowDraw*>(_data)->shadows;
			const float tile[] = { 0.25f, float(_cascade) * 0.5f - 0.75f, 0, 0 };
			bgfx::setUniform(shadows.u_shadowViewProjection, shadows.matrices[_cascade]);
			bgfx::setUniform(shadows.u_shadowTile, tile);
			bgfx::setScissor(_cascade * shadows.resolution, 0, shadows.resolution, shadows.resolution);
		}
	};
	struct DirectionalShadowSystem
	{
		static void destroyTargets(DirectionalShadowTargets& _shadows)
		{
			if (bgfx::isValid(_shadows.target)) { bgfx::destroy(_shadows.target); }
			if (bgfx::isValid(_shadows.atlas)) { bgfx::destroy(_shadows.atlas); }
			_shadows.target = BGFX_INVALID_HANDLE;
			_shadows.atlas = BGFX_INVALID_HANDLE;
			_shadows.resolution = 0;
		}

		static void resize(DirectionalShadowTargets& _shadows, uint16_t _resolution)
		{
			destroyTargets(_shadows);
			const uint64_t flags = BGFX_TEXTURE_RT | BGFX_SAMPLER_COMPARE_LEQUAL
				| BGFX_SAMPLER_MIP_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
			// Float depth preserves small occluders across large scene caster ranges.
			FROST_ASSERT(bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::D32F, flags),
				"32-bit float shadow depth textures are unsupported.");
			_shadows.atlas = bgfx::createTexture2D(uint16_t(_resolution * 4), _resolution,
				false, 1, bgfx::TextureFormat::D32F, flags);
			_shadows.target = bgfx::createFrameBuffer(1, &_shadows.atlas, false);
			bgfx::setName(_shadows.atlas, "Global Shadow");
			_shadows.resolution = _resolution;
		}

		static void startup(ResMutT<DirectionalShadowTargets> _shadows)
		{
			FROST_PROFILER_SCOPE("DirectionalShadowSystem::startup", 0xff66aadd);
			const bgfx::RendererType::Enum type = bgfx::getRendererType();
			const char* fragments[] = { "fs_shadow", "fs_shadow_masked" };
			for (uint8_t ii = 0; ii < 2; ++ii)
			{
				_shadows->programs[ii] = bgfx::createProgram(
					bgfx::createEmbeddedShader(s_embeddedShaders, type, "vs_shadow"),
					bgfx::createEmbeddedShader(s_embeddedShaders, type, fragments[ii]), true);
				_shadows->instancedPrograms[ii] = bgfx::createProgram(
					bgfx::createEmbeddedShader(s_embeddedShaders, type, "vs_shadow_instanced"),
					bgfx::createEmbeddedShader(s_embeddedShaders, type, fragments[ii]), true);
			}
			_shadows->sampler = bgfx::createUniform("s_shadowAtlas", bgfx::UniformType::Sampler);
			_shadows->u_shadowViewProjection = bgfx::createUniform("u_shadowViewProjection", bgfx::UniformType::Mat4);
			_shadows->u_shadowTile = bgfx::createUniform("u_shadowTile", bgfx::UniformType::Vec4);
			bgfx::setViewName(kRenderPassShadow, "Global Shadow");
			bgfx::setViewMode(kRenderPassShadow, bgfx::ViewMode::Default);
			_shadows->u_shadowMatrix = bgfx::createUniform("u_shadowMatrix", bgfx::UniformType::Mat4, 4);
			_shadows->u_shadowSplits = bgfx::createUniform("u_shadowSplits", bgfx::UniformType::Vec4);
			_shadows->u_shadowTexels = bgfx::createUniform("u_shadowTexels", bgfx::UniformType::Vec4);
			_shadows->u_shadowParameters = bgfx::createUniform("u_shadowParameters", bgfx::UniformType::Vec4);
			_shadows->u_shadowInfo = bgfx::createUniform("u_shadowInfo", bgfx::UniformType::Vec4);
			_shadows->u_shadowDirection = bgfx::createUniform("u_shadowDirection", bgfx::UniformType::Vec4);
			_shadows->u_sceneView = bgfx::createUniform("u_sceneView", bgfx::UniformType::Mat4);
			resize(*_shadows, 1); // Valid bindings even without an active shadow light.
		}


		static void update(World& _world, ResT<RenderFrame> _frame, ResMutT<DirectionalShadowResource> _settings,
			ResT<DirectionalLightResource> _lights, ResT<MeshRenderResource> _render,
			ResT<GraphicsSettings> _graphics, ResMutT<GraphicsStatsResource> _stats,
			ResT<SceneTargets> _targets, ResMutT<DirectionalShadowTargets> _shadows,
			ResMutT<MeshDrawResource> _draws)
		{
			FROST_PROFILER_SCOPE("DirectionalShadowSystem::update", 0xff66aadd);
			if (0 == _frame->width || 0 == _frame->height) { return; }
			_draws->count = 0;
			_shadows->active = false;
			if (_settings->distance <= 0.0f) { return; }
			if (NULL == findDirectionalLight(*_lights, _settings->light))
			{
				_settings->light = {};
				for (const auto& light : _lights->lights)
				{
					if (isVisible(_world, light.entity) && light.component.intensity > 0.0f) { _settings->light = light.entity; break; }
				}
			}
			if (UINT32_MAX == _settings->light.idx) { return; }
			if (!isVisible(_world, _settings->light)) { return; }
			const auto* light = findDirectionalLight(*_lights, _settings->light);
			if (NULL == light || light->component.intensity <= 0.0f
				|| max(light->component.color.x, max(light->component.color.y, light->component.color.z)) <= 0.0f) { return; }
			const uint16_t resolution = uint16_t(clamp(uint32_t(_settings->resolution), 16u,
				min(65535u, bgfx::getCaps()->limits.maxTextureSize) / 4));
			if (_shadows->resolution != resolution) { resize(*_shadows, resolution); }
			const Vec3 lightDirection = light->direction;
			const float lengthSq = dot(lightDirection, lightDirection);
			const Vec3 direction = mul(lightDirection, rsqrt(lengthSq));
			store(_shadows->direction, direction);
			const CameraComponent& camera = _frame->camera;
			const float nearPlane = camera.nearPlane;
			const float farPlane = min(camera.farPlane, _settings->distance);
			if (farPlane <= nearPlane) { return; }
			const bool homogeneous = bgfx::getCaps()->homogeneousDepth;
			const float aspect = float(_frame->width) / float(_frame->height);
			const Quaternion rotation = _frame->rotation;
			const Vec3 right = toXAxis(rotation), cameraUp = toYAxis(rotation), forward = toZAxis(rotation);
			const float lambda = CameraProjection::Orthographic == camera.projection ? 0.0f
				: clamp(_settings->splitLambda, 0.0f, 1.0f);
			for (uint8_t ii = 0; ii < 4; ++ii)
			{
				const float fraction = float(ii + 1) / 4.0f;
				_shadows->splits[ii] = lerp(nearPlane + (farPlane - nearPlane) * fraction,
					nearPlane * pow(farPlane / nearPlane, fraction), lambda);
			}
			float starts[4];
			for (uint8_t cascade = 0; cascade < 4; ++cascade)
			{
				const float previous = 0 == cascade ? nearPlane : _shadows->splits[cascade - 1];
				const float previousNear = cascade < 2 ? nearPlane : _shadows->splits[cascade - 2];
				starts[cascade] = max(nearPlane, previous - (previous - previousNear) * clamp(_settings->blend, 0.0f, 0.3f));
			}
			float lightView[16];
			const Vec3 up = abs(direction.y) > 0.99f ? Vec3{ 0.0f, 0.0f, 1.0f } : Vec3{ 0.0f, 1.0f, 0.0f };
			mtxLookAt(lightView, { 0.0f, 0.0f, 0.0f }, mul(direction, -1.0f), up);
			Aabb receivers[4] = { emptyBounds(), emptyBounds(), emptyBounds(), emptyBounds() };
			if (_graphics->frustumCulling)
			{
				for (uint32_t ii : _render->visible)
				{
					const MeshRenderItem& item = *_render->items.getPtr(ii);
					uint8_t mask = 0;
					for (uint8_t cascade = 0; cascade < 4; ++cascade)
					{
						if (item.visible && item.farDepth >= starts[cascade] && item.nearDepth <= _shadows->splits[cascade])
						{ mask |= uint8_t(1 << cascade); }
					}
					if (0 == mask) { continue; }
					const Aabb bounds = transformBounds(item.bounds, lightView);
					for (uint8_t cascade = 0; cascade < 4; ++cascade)
					{
						if (0 != (mask & (1 << cascade))) { receivers[cascade] = unionBounds(receivers[cascade], bounds); }
					}
				}
			}
			Aabb cascadeBounds[4];
			Plane cascadePlanes[4][6] = { { InitNone, InitNone, InitNone, InitNone, InitNone,
											  InitNone },
				{ InitNone, InitNone, InitNone, InitNone, InitNone, InitNone },
				{ InitNone, InitNone, InitNone, InitNone, InitNone, InitNone },
				{ InitNone, InitNone, InitNone, InitNone, InitNone, InitNone } };
			const Aabb sceneCasters = _render->casterBounds.min.x <= _render->casterBounds.max.x
				? transformBounds(_render->casterBounds, lightView)
				: Aabb{ { 0, 0, 0 }, { 0, 0, 0 } };
			MeshView views[4];
			for (uint8_t cascade = 0; cascade < 4; ++cascade)
			{
				const float start = starts[cascade];
				Vec3 corners[8] = { InitNone, InitNone, InitNone, InitNone, InitNone, InitNone, InitNone, InitNone };
				Vec3 center = { 0.0f, 0.0f, 0.0f };
				for (uint8_t ii = 0; ii < 8; ++ii)
				{
					const float depth = ii & 4 ? _shadows->splits[cascade] : start;
					const float height = CameraProjection::Orthographic == camera.projection
						? camera.orthographicHeight * 0.5f : depth * tan(toRad(camera.fov) * 0.5f);
					corners[ii] = add(_frame->position, add(mul(forward, depth),
						add(mul(right, (ii & 1 ? height : -height) * aspect), mul(cameraUp, ii & 2 ? height : -height))));
					center = add(center, corners[ii]);
				}
				center = mul(center, 1.0f / 8.0f);
				float radius = 0.0f;
				float minZ = kFloatLargest, maxZ = -kFloatLargest;
				for (const Vec3& corner : corners)
				{
					const Vec3 delta = sub(corner, center);
					radius = max(radius, sqrt(dot(delta, delta)));
					const float z = mul(corner, lightView).z;
					minZ = min(minZ, z); maxZ = max(maxZ, z);
				}
				// Stable square extents and snapping, as in bgfx/examples/16-shadowmaps.
				radius = ceil(radius * 16.0f) / 16.0f;
				radius *= float(resolution) / float(resolution - 2);
				const float texel = 2.0f * radius / float(resolution);
				_shadows->texels[cascade] = texel;
				const Vec3 lightCenter = mul(center, lightView);
				const float x = floor(lightCenter.x / texel + 0.5f) * texel;
				const float y = floor(lightCenter.y / texel + 0.5f) * texel;
				// Light-view -Z points upstream. Camera split depths bound receivers, never
				// casters.
				if (_settings->casterDistance > 0.0f) { minZ -= _settings->casterDistance; }
				else
				{
					// Bound upstream reach within the cascade's XY footprint. The projected
					// scene box also contains distant corners outside this footprint.
					float casterZ = sceneCasters.min.z;
					const Aabb& casters = _render->casterBounds;
					if (casters.min.x <= casters.max.x)
					{
						for (uint8_t axis = 0; axis < 3; ++axis)
						{
							const float z = lightView[axis * 4 + 2];
							if (abs(z) < 0.000001f) { continue; }
							const float a = lightView[axis * 4], b = lightView[axis * 4 + 1];
							const float center = a * x + b * y, extent = radius * (abs(a) + abs(b));
							const float bound = boundsAxis(z > 0.0f ? casters.min : casters.max, axis);
							casterZ = max(casterZ, (bound - center + (z > 0.0f ? -extent : extent)) / z);
						}
					}
					minZ = min(minZ, casterZ);
				}
				minZ -= texel;
				maxZ += texel;
				float projection[16];
				mtxOrtho(projection, x - radius, x + radius, y - radius, y + radius, minZ, maxZ, 0.0f, homogeneous);
				mtxMul(_shadows->matrices[cascade], lightView, projection);
				cascadeBounds[cascade].min = { x - radius, y - radius, minZ };
				cascadeBounds[cascade].max = { x + radius, y + radius, maxZ };

				MeshView& view = views[cascade];
				view.frustum = cascadePlanes[cascade];

				if (_graphics->frustumCulling)
				{
					// Bound potential receivers, then extrude toward the light. Casters need not be camera-visible.
					Aabb bounds = receivers[cascade];
					const float margin = texel * (1.0f + max(0.0f, _settings->normalBias) + max(0.0f, _settings->filterRadius));
					const Vec3 padding = { margin, margin, margin };
					bounds.min = sub(bounds.min, padding);
					bounds.max = add(bounds.max, padding);
					bounds.min.z = minZ;
					cascadeBounds[cascade].min = max(cascadeBounds[cascade].min, bounds.min);
					cascadeBounds[cascade].max = min(cascadeBounds[cascade].max, bounds.max);
					bounds = cascadeBounds[cascade];
					view.enabled = bounds.min.x <= bounds.max.x && bounds.min.y <= bounds.max.y && bounds.min.z <= bounds.max.z;
				}
				boundsPlanes(cascadePlanes[cascade], cascadeBounds[cascade], lightView);
			}
			// One atlas pass and clear. Transform/cull each group once for all cascades.
			bgfx::setViewRect(kRenderPassShadow, 0, 0, uint16_t(resolution * 4), resolution);
			bgfx::setViewFrameBuffer(kRenderPassShadow, _shadows->target);
			bgfx::setViewClear(kRenderPassShadow, BGFX_CLEAR_DEPTH, 0, 1.0f);
			bgfx::setViewTransform(kRenderPassShadow, NULL, NULL);
			bgfx::touch(kRenderPassShadow);
			DirectionalShadowDraw binding = { &*_shadows };
			MeshPass pass;
			pass.view = kRenderPassShadow;
			pass.depthOnly = true;
			pass.state = BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS;
			memCopy(pass.programs, _shadows->programs, sizeof(pass.programs));
			memCopy(pass.instancedPrograms, _shadows->instancedPrograms, sizeof(pass.instancedPrograms));
			pass.bind = DirectionalShadowDraw::bind;
			pass.data = &binding;
			gatherMeshes(*_render, *_draws, pass, views, 4, *_graphics, _stats->shadows);
			submitMeshes(*_draws, s_materialContext->uniforms, pass, *_graphics, _stats->shadows);

			_shadows->active = true;
		}

		static void shutdown(ResMutT<DirectionalShadowTargets> _shadows)
		{
			FROST_PROFILER_SCOPE("DirectionalShadowSystem::shutdown", 0xff66aadd);
			destroyTargets(*_shadows);
			for (bgfx::ProgramHandle program : _shadows->programs) { bgfx::destroy(program); }
			for (bgfx::ProgramHandle program : _shadows->instancedPrograms)
			{
				if (bgfx::isValid(program)) { bgfx::destroy(program); }
			}
			bgfx::destroy(_shadows->sampler);
			bgfx::destroy(_shadows->u_shadowViewProjection);
			bgfx::destroy(_shadows->u_shadowTile);
			bgfx::destroy(_shadows->u_shadowMatrix);
			bgfx::destroy(_shadows->u_shadowSplits);
			bgfx::destroy(_shadows->u_shadowTexels);
			bgfx::destroy(_shadows->u_shadowParameters);
			bgfx::destroy(_shadows->u_shadowInfo);
			bgfx::destroy(_shadows->u_shadowDirection);
			bgfx::destroy(_shadows->u_sceneView);
		}
	};

	struct LocalShadowDraw
	{
		const LocalShadowTargets* targets;
		const LocalLight* light;
		float matrices[6][16];
		static void bind(const void* _data, uint8_t _face)
		{
			const LocalShadowDraw& draw = *static_cast<const LocalShadowDraw*>(_data);
			const LocalLightParameters& light = draw.light->parameters;
			const uint16_t tile = uint16_t(light.colorType[3] == 1.0f ? draw.targets->points * 6 + draw.light->slot - draw.targets->points : draw.light->slot * 6 + _face);
			const uint16_t x = tile % draw.targets->columns, y = tile / draw.targets->columns;
			float parameters[3][4] = {};
			memCopy(parameters[0], light.positionRange, 16);
			memCopy(parameters[1], light.directionCone, 12);
			parameters[1][3] = 1.0f == light.colorType[3] ? 1.0f : 0.0f;
			parameters[2][0] = 1.0f / float(draw.targets->columns);
			parameters[2][1] = 1.0f / float(draw.targets->rows);
			parameters[2][2] = (float(x) * 2.0f + 1.0f) / float(draw.targets->columns) - 1.0f;
			parameters[2][3] = 1.0f - (float(y) * 2.0f + 1.0f) / float(draw.targets->rows);
			bgfx::setUniform(draw.targets->parameters, parameters, 3);
			bgfx::setUniform(draw.targets->camera, draw.matrices[_face]);
			bgfx::setScissor(x * draw.targets->resolution, y * draw.targets->resolution,
				draw.targets->resolution, draw.targets->resolution);
		}
	};
	struct LocalShadowSystem
	{
		static void startup(ResMutT<LocalShadowTargets> _shadows, ResT<LocalShadowResource> _settings)
		{
			FROST_PROFILER_SCOPE("LocalShadowSystem::startup", 0xff66aadd);
			_shadows->programs[0] = createProgram("vs_local_shadow", "fs_local_shadow");
			_shadows->programs[1] = createProgram("vs_local_shadow", "fs_local_shadow_masked");
			_shadows->instanced[0] = createProgram("vs_local_shadow_instanced", "fs_local_shadow");
			_shadows->instanced[1] = createProgram("vs_local_shadow_instanced", "fs_local_shadow_masked");
			_shadows->copy = bgfx::createProgram(bgfx::createEmbeddedShader(s_embeddedShaders, bgfx::getRendererType(), "cs_local_shadow_copy"), true);
			_shadows->parameters = bgfx::createUniform("u_localShadow", bgfx::UniformType::Vec4, 3);
			_shadows->camera = bgfx::createUniform("u_localShadowViewProjection", bgfx::UniformType::Mat4);
			_shadows->copyParameters = bgfx::createUniform("u_localShadowCopy", bgfx::UniformType::Vec4, 2);
			_shadows->copyTypes = bgfx::createUniform("u_localShadowTypes", bgfx::UniformType::Vec4, 8);
			_shadows->atlasSampler = bgfx::createUniform("s_localShadowAtlas", bgfx::UniformType::Sampler);
			bgfx::setViewName(kRenderPassStaticLocalShadow, "Static Local Shadow");
			bgfx::setViewMode(kRenderPassStaticLocalShadow, bgfx::ViewMode::Sequential);
			bgfx::setViewName(kRenderPassStaticShadowCopy, "Static Shadow Copy");
			bgfx::setViewName(kRenderPassLocalShadow, "Local Shadow");
			bgfx::setViewMode(kRenderPassLocalShadow, bgfx::ViewMode::Sequential);
			resize(*_shadows, *_settings);
		}
		static void destroyTargets(LocalShadowTargets& _local)
		{
			if (bgfx::isValid(_local.target)) { bgfx::destroy(_local.target); }
			if (bgfx::isValid(_local.atlas)) { bgfx::destroy(_local.atlas); }
			_local.target = BGFX_INVALID_HANDLE;
			_local.atlas = BGFX_INVALID_HANDLE;
			if (bgfx::isValid(_local.point)) { bgfx::destroy(_local.point); }
			if (bgfx::isValid(_local.spot)) { bgfx::destroy(_local.spot); }
			if (bgfx::isValid(_local.staticPoint)) { bgfx::destroy(_local.staticPoint); }
			if (bgfx::isValid(_local.staticSpot)) { bgfx::destroy(_local.staticSpot); }
			_local.staticPoint = _local.staticSpot = BGFX_INVALID_HANDLE;
			_local.point = _local.spot = BGFX_INVALID_HANDLE;
			for (LocalShadowEntry& entry : _local.entries) { entry = {}; }
			_local.resolution = 0;
		}

		static void resize(LocalShadowTargets& _local, const LocalShadowResource& _settings)
		{
			destroyTargets(_local);
			_local.points = _settings.maxPointLights; _local.spots = _settings.maxSpotLights;
			FROST_ASSERT(_local.points + _local.spots <= kMaxLocalShadows, "Local shadow capacities exceed the shader limit.");
			const uint16_t faces = max(uint16_t(1), uint16_t(_local.points * 6 + _local.spots));
			_local.columns = min(uint16_t(15), faces); _local.rows = (faces + _local.columns - 1) / _local.columns;
			const uint16_t limit = uint16_t(bgfx::getCaps()->limits.maxTextureSize / max(_local.columns, _local.rows));
			const uint16_t _resolution = min(clamp(_settings.resolution, uint16_t(64), uint16_t(2048)), limit);
			// Keep array-shaped bindings for zero/one capacity; unused types cost only 1x1 texels.
			const uint16_t pointSize = _local.points ? _resolution : 1, spotSize = _local.spots ? _resolution : 1;
			const uint64_t flags = BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP
				| BGFX_SAMPLER_W_CLAMP | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT;
			FROST_ASSERT(0 != (bgfx::getCaps()->supported & BGFX_CAPS_TEXTURE_CUBE_ARRAY)
				&& 0 != (bgfx::getCaps()->supported & BGFX_CAPS_COMPUTE), "Local shadows require compute and cubemap arrays.");
			_local.point = bgfx::createTextureCube(pointSize, false, max(uint16_t(2), _local.points), bgfx::TextureFormat::R32F, flags);
			_local.spot = bgfx::createTexture2D(spotSize, spotSize, false, max(uint16_t(2), _local.spots), bgfx::TextureFormat::R32F, flags);
			_local.staticPoint = bgfx::createTextureCube(pointSize, false, max(uint16_t(2), _local.points), bgfx::TextureFormat::R32F, flags);
			_local.staticSpot = bgfx::createTexture2D(spotSize, spotSize, false, max(uint16_t(2), _local.spots), bgfx::TextureFormat::R32F, flags);
			bgfx::setName(_local.staticPoint, "Cached point/rect shadows");
			bgfx::setName(_local.staticSpot, "Cached spot shadows");
			_local.atlas = bgfx::createTexture2D(_resolution * _local.columns, _resolution * _local.rows,
				false, 1, bgfx::TextureFormat::D16, BGFX_TEXTURE_RT | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT);
			bgfx::Attachment attachment;
			attachment.init(_local.atlas, bgfx::Access::Write, 0, 1, 0, 0);
			_local.target = bgfx::createFrameBuffer(1, &attachment, false);
			bgfx::setName(_local.atlas, "Local Shadow - depth atlas");
			bgfx::setName(_local.point, "Local Shadow - point/rect cube array (six slices per light)");
			bgfx::setName(_local.spot, "Local Shadow - spot array (one slice per light)");
			_local.resolution = _resolution;
		}

		static void beginAtlas(bgfx::ViewId _view, const LocalShadowTargets& _shadows)
		{
			bgfx::setViewRect(_view, 0, 0, _shadows.resolution * _shadows.columns, _shadows.resolution * _shadows.rows);
			bgfx::setViewFrameBuffer(_view, _shadows.target);
			bgfx::setViewClear(_view, BGFX_CLEAR_DEPTH, 0, 1.0f);
			bgfx::setViewTransform(_view, NULL, NULL);
			bgfx::touch(_view);
		}

		static void gather(const MeshRenderResource& _meshes, MeshDrawResource& _draws, const GraphicsSettings& _graphics,
			const LocalShadowResource& _settings, const LocalShadowTargets& _shadows, LocalLight& _light,
			bgfx::ViewId _view, ShadowCasters _casters, MeshPass& _pass, LocalShadowDraw& _binding, MeshPassStats& _stats)
		{
			const auto& parameters = _light.parameters;
			const bool spot = parameters.colorType[3] == 1.0f;
			const Vec3 position = load<Vec3>(parameters.positionRange);
			const float range = parameters.positionRange[3];
			const Vec3 extent = { range, range, range };
			const Aabb bounds = { sub(position, extent), add(position, extent) };
			float projection[16];
			if (!spot) { mtxProj(projection, 90.0f,
				1.0f, clamp(_settings.nearPlane, 0.001f, range * 0.25f), range, bgfx::getCaps()->homogeneousDepth); }
			_binding.targets = &_shadows; _binding.light = &_light;
			Plane frusta[6][6] = {
				{ InitNone, InitNone, InitNone, InitNone, InitNone, InitNone }, { InitNone, InitNone, InitNone, InitNone, InitNone, InitNone },
				{ InitNone, InitNone, InitNone, InitNone, InitNone, InitNone }, { InitNone, InitNone, InitNone, InitNone, InitNone, InitNone },
				{
					InitNone, InitNone, InitNone, InitNone, InitNone, InitNone }, { InitNone, InitNone, InitNone, InitNone, InitNone, InitNone
				}
			};
			MeshView views[6]; const uint8_t faces = spot ? 1 : 6;
			for (uint8_t face = 0; face < faces; ++face)
			{
				float view[16];
				if (spot) { memCopy(_binding.matrices[face], _light.projection, sizeof(_light.projection)); }
				else { cubeView(view, position, face); mtxMul(_binding.matrices[face], view, projection); }
				buildFrustumPlanes(frusta[face], _binding.matrices[face], bgfx::getCaps()->homogeneousDepth);
				views[face].frustum = frusta[face]; views[face].bounds = &bounds;
			}
			_pass.view = _view; _pass.depthOnly = true; _pass.casters = _casters;
			_pass.state = BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS;
			memCopy(_pass.programs, _shadows.programs, sizeof(_pass.programs));
			memCopy(_pass.instancedPrograms, _shadows.instanced, sizeof(_pass.instancedPrograms));
			_pass.bind = LocalShadowDraw::bind; _pass.data = &_binding;
			gatherMeshes(_meshes, _draws, _pass, views, faces, _graphics, _stats);
		}

		static void copy(bgfx::ViewId _view, const LocalShadowTargets& _shadows, const float* _types, bool _static)
		{
			float parameters[] = { float(_shadows.resolution), float(_shadows.columns), float(_shadows.rows), bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f, float(_shadows.points), 0, 0, 0 };
			bgfx::setUniform(_shadows.copyParameters, parameters, 2);
			bgfx::setUniform(_shadows.copyTypes, _types, 8);
			bgfx::setTexture(2, _shadows.atlasSampler, _shadows.atlas);
			bgfx::setImage(0, _static ? _shadows.staticPoint : _shadows.point, 0, max(uint16_t(2), _shadows.points) * 6, 0, bgfx::Access::Write);
			bgfx::setImage(1, _static ? _shadows.staticSpot : _shadows.spot, 0, max(uint16_t(2), _shadows.spots), 0, bgfx::Access::Write);
			bgfx::dispatch(_view, _shadows.copy, (_shadows.resolution + 7) / 8, (_shadows.resolution + 7) / 8, _shadows.points * 6 + _shadows.spots);
		}

		static void update(ResT<RenderFrame> _frame, ResT<MeshRenderResource> _meshes,
			ResT<SceneTargets> _targets, ResMutT<MeshDrawResource> _draws, ResT<GraphicsSettings> _graphics,
			ResT<LocalShadowResource> _settings, ResMutT<LocalLightResource> _local,
			ResMutT<LocalShadowTargets> _shadows, ResMutT<GraphicsStatsResource> _stats)
		{
			FROST_PROFILER_SCOPE("LocalShadowSystem::update", 0xff66aadd);
			if (0 == _frame->width || 0 == _frame->height) { return; }
			uint32_t points = 0, spots = 0;
			for (uint32_t ii = 0; ii < _local->count; ++ii)
			{
				const LocalLight& light = *_local->lights.getPtr(ii);
				if (light.castShadows) { if (light.parameters.colorType[3] == 1.0f) { ++spots; } else { ++points; } }
			}
			FROST_ASSERT(points <= _shadows->points && spots <= _shadows->spots, "Scene exceeds authored local shadow capacities.");
			if (points + spots == 0) { for (LocalShadowEntry& entry : _shadows->entries) { entry = {}; } return; }
			if (_shadows->revision != _settings->revision || _shadows->nearPlane != _settings->nearPlane || _shadows->lods != _graphics->lods)
			{
				for (LocalShadowEntry& entry : _shadows->entries) { entry.captured = false; }
				_shadows->revision = _settings->revision; _shadows->nearPlane = _settings->nearPlane; _shadows->lods = _graphics->lods;
			}
			// Reclaim removed lights before assigning new identities; visibility never owns a cache slot.
			for (LocalShadowEntry& entry : _shadows->entries)
			{
				bool live = false;
				for (uint32_t ii = 0; ii < _local->count && !live; ++ii)
				{
					const LocalLight& light = *_local->lights.getPtr(ii);
					live = light.castShadows && light.entity == entry.entity && uint8_t(light.parameters.colorType[3]) == entry.type;
				}
				if (!live) { entry = {}; }
			}
			float staticTypes[32], dynamicTypes[32];
			for (uint8_t ii = 0; ii < 32; ++ii) { staticTypes[ii] = dynamicTypes[ii] = -1.0f; }
			bool capture = false, dynamic = false;
			for (uint32_t ii = 0; ii < _local->count; ++ii)
			{
				LocalLight& light = *_local->lights.getPtr(ii);
				if (!light.castShadows) { continue; }
				const bool spot = light.parameters.colorType[3] == 1.0f;
				if (spot)
				{
					// Sampling cached spot depth still needs this matrix when dynamic gathering is skipped.
					const auto& parameters = light.parameters;
					const Vec3 position = load<Vec3>(parameters.positionRange);
					const float range = parameters.positionRange[3];
					float view[16], projection[16];
					mtxLookAt(view, position, add(position, load<Vec3>(parameters.directionCone)), load<Vec3>(parameters.upHeight));
					mtxProj(projection, toDeg(acos(parameters.directionCone[3])) * 2.0f, 1.0f,
						clamp(_settings->nearPlane, 0.001f, range * 0.25f), range, bgfx::getCaps()->homogeneousDepth);
					mtxMul(light.projection, view, projection);
				}
				const uint16_t first = spot ? _shadows->points : 0, end = spot ? _shadows->points + _shadows->spots : _shadows->points;
				uint16_t slot = first;
				for (; slot < end; ++slot)
				{
					if (_shadows->entries[slot].entity == light.entity && _shadows->entries[slot].type == uint8_t(light.parameters.colorType[3])) { break; }
				}
				if (slot == end) { for (slot = first; slot < end && _shadows->entries[slot].entity.idx != UINT32_MAX; ++slot) {} }
				LocalShadowEntry& entry = _shadows->entries[slot];
				entry.entity = light.entity; entry.type = uint8_t(light.parameters.colorType[3]); light.slot = int16_t(slot);
				const auto& source = entry.source;
				if (0 != memCmp(source.positionRange, light.parameters.positionRange, 16)
					|| 0 != memCmp(source.directionCone, light.parameters.directionCone, 16)
					|| 0 != memCmp(source.upHeight, light.parameters.upHeight, 12)) { entry.captured = false; }
				entry.source = light.parameters;
				if (!light.cacheShadows) { entry.captured = false; continue; }
				light.parameters.shape[3] = 1.0f; // bit 0: static depth; bit 1: current dynamic depth.
				if (entry.captured)
				{
					const Vec3 position = load<Vec3>(light.parameters.positionRange);
					const float range = light.parameters.positionRange[3];
					const Vec3 extent = { range, range, range };
					for (const Aabb& changed : _meshes->changes)
					{
						if (overlap(changed, Aabb{ sub(position, extent), add(position, extent) }))
						{
							entry.captured = false;
							break;
						}
					}
				}
				if (entry.captured) { continue; }
				if (!capture) { beginAtlas(kRenderPassStaticLocalShadow, *_shadows); capture = true; }
				MeshPass pass; LocalShadowDraw binding;
				gather(*_meshes, *_draws, *_graphics, *_settings, *_shadows, light,
					kRenderPassStaticLocalShadow, ShadowCasters::Static, pass, binding, _stats->cachedLocalShadows);
				submitMeshes(*_draws, s_materialContext->uniforms, pass, *_graphics, _stats->cachedLocalShadows);
				staticTypes[slot] = entry.type == 1 ? 1.0f : 0.0f; entry.captured = true; ++_stats->shadowCaptures;
			}
			if (capture)
			{
				// A separate consumer view detaches the atlas DSV before copying, before dynamic rasterization clears it.
				bgfx::setViewFrameBuffer(kRenderPassStaticShadowCopy, _targets->lighting);
				copy(kRenderPassStaticShadowCopy, *_shadows, staticTypes, true);
			}
			for (uint32_t ii = 0; ii < _local->count; ++ii)
			{
				LocalLight& light = *_local->lights.getPtr(ii);
				if (!light.castShadows || !light.visible || max(light.parameters.colorType[0], max(light.parameters.colorType[1], light.parameters.colorType[2])) <= 0.0f) { continue; }
				if (light.cacheShadows && _meshes->dynamicCasters == 0) { continue; }
				MeshPass pass; LocalShadowDraw binding;
				gather(*_meshes, *_draws, *_graphics, *_settings, *_shadows, light, kRenderPassLocalShadow,
					light.cacheShadows ? ShadowCasters::Dynamic : ShadowCasters::All, pass, binding, _stats->localShadows);
				if (0 == _draws->count) { continue; }
				if (!dynamic) { beginAtlas(kRenderPassLocalShadow, *_shadows); dynamic = true; }
				submitMeshes(*_draws, s_materialContext->uniforms, pass, *_graphics, _stats->localShadows);
				dynamicTypes[light.slot] = light.parameters.colorType[3] == 1.0f ? 1.0f : 0.0f;
				light.parameters.shape[3] += 2.0f;
			}
			if (dynamic) { copy(kRenderPassLocalLight, *_shadows, dynamicTypes, false); }
		}

		static void shutdown(ResMutT<LocalShadowTargets> _shadows)
		{
			FROST_PROFILER_SCOPE("LocalShadowSystem::shutdown", 0xff66aadd);
			destroyTargets(*_shadows);
			for (auto program : _shadows->programs) { bgfx::destroy(program); }
			for (auto program : _shadows->instanced) { bgfx::destroy(program); }
			bgfx::destroy(_shadows->copy);
			const bgfx::UniformHandle uniforms[] = { _shadows->parameters, _shadows->camera, _shadows->copyParameters, _shadows->copyTypes, _shadows->atlasSampler };
			for (auto uniform : uniforms) { bgfx::destroy(uniform); }
		}
	};

} // namespace frost

#endif // FROST_GRAPHICS_PASS_SHADOWS_H
