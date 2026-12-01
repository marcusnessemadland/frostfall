/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_GRAPHICS_PASS_LIGHT_H
#define FROST_GRAPHICS_PASS_LIGHT_H

#include <frost/profiler.h>
#include "graphics_p.h"

namespace frost
{
	struct LightResource
	{
		bgfx::ProgramHandle program = BGFX_INVALID_HANDLE, composition = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle directDiffuse = BGFX_INVALID_HANDLE, directSpecular = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle skyDiffuse = BGFX_INVALID_HANDLE, indirectDiffuse = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle s_normal = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle s_albedo = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_sunDirection = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_sunLuminance = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle s_material = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle s_emissive = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle s_depth = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_invSceneViewProj = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_sceneCamera = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_sceneDirection = BGFX_INVALID_HANDLE;
	};

	struct LightSystem
	{
		static void startup(ResMutT<LightResource> _light)
		{
			FROST_PROFILER_SCOPE("LightSystem::startup", 0xff66aadd);
			bgfx::setViewName(kRenderPassLight, "Global Light");
			bgfx::setViewMode(kRenderPassLight, bgfx::ViewMode::Sequential);

			const bgfx::RendererType::Enum type = bgfx::getRendererType();
			_light->program = bgfx::createProgram(
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "vs_deferred_light"),
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "fs_deferred_light"), true);


			_light->s_normal = bgfx::createUniform("s_normal", bgfx::UniformType::Sampler);
			_light->s_albedo = bgfx::createUniform("s_albedo", bgfx::UniformType::Sampler);
			_light->s_material = bgfx::createUniform("s_material", bgfx::UniformType::Sampler);
			_light->s_emissive = bgfx::createUniform("s_emissive", bgfx::UniformType::Sampler);
			_light->s_depth = bgfx::createUniform("s_depth", bgfx::UniformType::Sampler);
			_light->u_invSceneViewProj = bgfx::createUniform("u_invSceneViewProj", bgfx::UniformType::Mat4);
			_light->u_sceneCamera = bgfx::createUniform("u_sceneCamera", bgfx::UniformType::Vec4);
			_light->u_sceneDirection = bgfx::createUniform("u_sceneDirection", bgfx::UniformType::Vec4);
			_light->u_sunDirection = bgfx::createUniform("u_sunDirection", bgfx::UniformType::Vec4);
			_light->u_sunLuminance = bgfx::createUniform("u_sunLuminance", bgfx::UniformType::Vec4);

			_light->composition = createProgram("vs_deferred_light", "fs_lighting");
			_light->directDiffuse = bgfx::createUniform("s_directDiffuse", bgfx::UniformType::Sampler);
			_light->directSpecular = bgfx::createUniform("s_directSpecular", bgfx::UniformType::Sampler);
			_light->skyDiffuse = bgfx::createUniform("s_skyDiffuse", bgfx::UniformType::Sampler);
			_light->indirectDiffuse = bgfx::createUniform("s_indirectDiffuse", bgfx::UniformType::Sampler);
			bgfx::setViewName(kRenderPassComposition, "Lighting Composition");
		}
		static void collect(World& _world, ResMutT<TransformResource> _transforms,
			QueryT<Entity, const DirectionalLightComponent&> _lights, ResMutT<DirectionalLightResource> _directional)
		{
			FROST_PROFILER_SCOPE("LightSystem::collect", 0xff66aadd);
			for (auto& light : _directional->lights) { light.seen = false; }
			_lights.each([&](Entity _entity, const DirectionalLightComponent& _component)
			{
				auto found = std::find_if(_directional->lights.begin(), _directional->lights.end(),
					[&](const DirectionalLight& _light) { return _light.entity == _entity; });
				const bool fresh = found == _directional->lights.end();
				if (fresh) { _directional->lights.push_back({}); found = _directional->lights.end() - 1; }
				found->entity = _entity; found->seen = true;
				if (fresh || !_component.isStatic || !found->component.isStatic)
				{
					found->component = _component;
					found->component.intensity = isFinite(_component.intensity) ? max(0.0f, _component.intensity) : 0.0f;
					found->component.color = max(_component.color, { 0, 0, 0 });
					found->direction = directionalLightDirection(_world, _entity, *_transforms);
				}
			});
			std::erase_if(_directional->lights, [](const DirectionalLight& _light) { return !_light.seen; });
		}
		static void bindScene(const RenderFrame& _frame, const SceneTargets& _gbuffer, const LightResource& _light)
		{
			bgfx::setTexture(0, _light.s_normal, _gbuffer.textures[1]);
			bgfx::setTexture(1, _light.s_albedo, _gbuffer.textures[0]);
			bgfx::setTexture(2, _light.s_material, _gbuffer.textures[3]);
			bgfx::setTexture(3, _light.s_emissive, _gbuffer.textures[4]);
			bgfx::setTexture(4, _light.s_depth, _gbuffer.textures[2]);
			bgfx::setUniform(_light.u_invSceneViewProj, _frame.inverseViewProjection);
			bgfx::setUniform(_light.u_sceneCamera, _frame.cameraPosition);
			bgfx::setUniform(_light.u_sceneDirection, _frame.cameraDirection);
		}
		static void update(World& _world, ResT<RenderFrame> _frame, ResT<SceneTargets> _targets, ResT<MeshDrawResource> _draws,
			ResT<DirectionalLightResource> _directional, ResT<LightResource> _light,
			ResT<DirectionalShadowTargets> _shadows, ResT<DirectionalShadowResource> _shadowSettings)
		{
			FROST_PROFILER_SCOPE("LightSystem::update", 0xff66aadd);
			if (0 == _frame->width || 0 == _frame->height) { return; }

			bgfx::setViewRect(kRenderPassLight, 0, 0, _frame->width, _frame->height);
			bgfx::setViewFrameBuffer(kRenderPassLight, _targets->direct);
			bgfx::setViewClear(kRenderPassLight, BGFX_CLEAR_COLOR, UINT32_C(0x00000000));
			bgfx::setViewTransform(kRenderPassLight, NULL, NULL);
			bgfx::touch(kRenderPassLight);

			for (const auto& light : _directional->lights)
			{
				const Entity _entity = light.entity;
				const auto& _component = light.component;
				if (!isVisible(_world, _entity)) continue;
				if (0.0f == _component.intensity)
				{
					continue;
				}

				const Vec3 lightDirection = light.direction;
				const float lengthSq = dot(lightDirection, lightDirection);


				float direction[4] = {};
				store(direction, mul(lightDirection, rsqrt(lengthSq)));

				const Vec3 color = {
					max(0.0f, _component.color.x), max(0.0f, _component.color.y), max(0.0f, _component.color.z)
				};
				float luminance[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
				store(luminance, mul(color, _component.intensity));

				fullscreenTriangle(*_draws);

				bgfx::setUniform(_light->u_sunDirection, direction);
				bgfx::setUniform(_light->u_sunLuminance, luminance);
				bindScene(*_frame, *_targets, *_light);
				bindShadows(*_shadows, *_shadowSettings, *_frame, _entity == _shadowSettings->light);
				bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_ADD);
				bgfx::submit(kRenderPassLight, _light->program);
			}
		}
		static void compose(ResT<RenderFrame> _frame, ResT<SceneTargets> _targets,
			ResT<MeshDrawResource> _draws, ResT<LightResource> _light)
		{
			if (0 == _frame->width || 0 == _frame->height) { return; }
			bgfx::setViewRect(kRenderPassComposition, 0, 0, _frame->width, _frame->height);
			bgfx::setViewFrameBuffer(kRenderPassComposition, _targets->lighting);
			bgfx::setViewClear(kRenderPassComposition, BGFX_CLEAR_COLOR, 0);
			bindScene(*_frame, *_targets, *_light);
			bgfx::setTexture(5, _light->directDiffuse, _targets->light[LightingBuffer::DirectDiffuse]);
			bgfx::setTexture(6, _light->directSpecular, _targets->light[LightingBuffer::DirectSpecular]);
			bgfx::setTexture(7, _light->skyDiffuse, _targets->light[LightingBuffer::SkyDiffuse]);
			bgfx::setTexture(8, _light->indirectDiffuse, _targets->light[LightingBuffer::IndirectDiffuse]);
			fullscreenTriangle(*_draws);
			bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
			bgfx::submit(kRenderPassComposition, _light->composition);
		}
		static void shutdown(ResMutT<LightResource> _light)
		{
			FROST_PROFILER_SCOPE("LightSystem::shutdown", 0xff66aadd);
			bgfx::destroy(_light->composition);
			bgfx::destroy(_light->directDiffuse); bgfx::destroy(_light->directSpecular);
			bgfx::destroy(_light->skyDiffuse); bgfx::destroy(_light->indirectDiffuse);
			bgfx::destroy(_light->program);
			bgfx::destroy(_light->s_normal);
			bgfx::destroy(_light->s_albedo);
			bgfx::destroy(_light->s_material);
			bgfx::destroy(_light->s_emissive);
			bgfx::destroy(_light->s_depth);
			bgfx::destroy(_light->u_invSceneViewProj);
			bgfx::destroy(_light->u_sceneCamera);
			bgfx::destroy(_light->u_sceneDirection);
			bgfx::destroy(_light->u_sunDirection);
			bgfx::destroy(_light->u_sunLuminance);
		}
	};
	struct LocalLightTargets
	{
		bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle parameters = BGFX_INVALID_HANDLE, projection = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle pointSampler = BGFX_INVALID_HANDLE, spotSampler = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle staticPointSampler = BGFX_INVALID_HANDLE, staticSpotSampler = BGFX_INVALID_HANDLE;
	};
	struct LocalLightSystem
	{
		static void startup(World& _world, ResMutT<LocalLightResource> _local, ResMutT<LocalLightTargets> _lighting)
		{
			FROST_PROFILER_SCOPE("LocalLightSystem::startup", 0xff66aadd);
			_local->lights.setAllocator(_world.getAllocator());
			_lighting->program = createProgram("vs_deferred_light", "fs_local_light");
			_lighting->parameters = bgfx::createUniform("u_localLight", bgfx::UniformType::Vec4, 7);
			_lighting->projection = bgfx::createUniform("u_localProjection", bgfx::UniformType::Mat4);
			_lighting->pointSampler = bgfx::createUniform("s_pointShadows", bgfx::UniformType::Sampler);
			_lighting->spotSampler = bgfx::createUniform("s_spotShadows", bgfx::UniformType::Sampler);
			_lighting->staticPointSampler = bgfx::createUniform("s_staticPointShadows", bgfx::UniformType::Sampler);
			_lighting->staticSpotSampler = bgfx::createUniform("s_staticSpotShadows", bgfx::UniformType::Sampler);
			bgfx::setViewName(kRenderPassLocalLight, "Local Light");
			bgfx::setViewMode(kRenderPassLocalLight, bgfx::ViewMode::Sequential);
		}
		template<typename Ty>
		static LocalLight* append(World& _world, LocalLightResource& _local, const RenderFrame& _frame,
			Entity _entity, const Ty& _component, TransformResource& _transforms, float _type)
		{
			if (!isFinite(_component.intensity) || _component.intensity < 0.0f
				|| !isFinite(_component.range) || _component.range <= 0.01f)
			{
				return NULL;
			}
			float matrix[16];
			if (!worldTransform(matrix, _world, _entity, _transforms)) { return NULL; }
			const Vec3 position = { matrix[12], matrix[13], matrix[14] };
			const Vec3 extent = { _component.range, _component.range, _component.range };
			const bool visible = visibleBounds({ sub(position, extent), add(position, extent) }, _frame.frustum);
			if (_local.count == _local.lights.getCapacity())
			{
				_local.lights.setCapacity(max(32u, _local.count * 2), _local.count);
			}
			LocalLight& light = *_local.lights.getPtr(_local.count++);
			light = {};
			light.entity = _entity; light.visible = visible; light.cacheShadows = _component.cacheShadows;
			light.castShadows = _component.castShadows;
			store(light.parameters.positionRange, position);
			light.parameters.positionRange[3] = _component.range;
			store(light.parameters.colorType, mul(max(_component.color, { 0, 0, 0 }), _component.intensity));
			light.parameters.colorType[3] = _type;
			store(light.parameters.directionCone, normalize({ matrix[8], matrix[9], matrix[10] }));
			store(light.parameters.rightWidth, normalize({ matrix[0], matrix[1], matrix[2] }));
			store(light.parameters.upHeight, normalize({ matrix[4], matrix[5], matrix[6] }));
			light.parameters.shape[1] = clamp(_component.sourceRadius, 0.01f, _component.range * 0.25f);
			return &light;
		}

		static void collect(World& _world, ResT<RenderFrame> _frame, ResMutT<TransformResource> _transforms,
			ResMutT<LocalLightResource> _local, ResMutT<GraphicsStatsResource> _stats,
			QueryT<Entity, const PointLightComponent&> _points, QueryT<Entity, const SpotLightComponent&> _spots,
			QueryT<Entity, const RectLightComponent&> _rects)
		{
			FROST_PROFILER_SCOPE("LocalLightSystem::collect", 0xff66aadd);
			_local->count = 0;
			_points.each([&](Entity _entity, const PointLightComponent& _light)
			{
				if (!isVisible(_world, _entity)) return;
				append(_world, *_local, *_frame, _entity, _light, *_transforms, 0.0f);
			});
			_spots.each([&](Entity _entity, const SpotLightComponent& _light)
			{
				if (!isVisible(_world, _entity)) return;
				if (auto* light = append(_world, *_local, *_frame, _entity, _light, *_transforms, 1.0f))
				{
					light->parameters.directionCone[3] = cos(toRad(clamp(_light.outerAngle, 0.1f, 89.0f)));
					light->parameters.shape[0] = cos(toRad(clamp(_light.innerAngle, 0.0f, clamp(_light.outerAngle, 0.1f, 89.0f))));
				}
			});
			_rects.each([&](Entity _entity, const RectLightComponent& _light)
			{
				if (!isVisible(_world, _entity)) return;
				if (auto* light = append(_world, *_local, *_frame, _entity, _light, *_transforms, 2.0f))
				{
					light->parameters.rightWidth[3] = max(0.001f, _light.width) * 0.5f;
					light->parameters.upHeight[3] = max(0.001f, _light.height) * 0.5f;
					if (_light.twoSided) { light->parameters.shape[2] = 1.0f; }
				}
			});
			_stats->localLights = _local->count;
		}
		static void update(ResT<RenderFrame> _frame, ResT<SceneTargets> _targets, ResT<LightResource> _light,
			ResT<LocalLightResource> _local, ResT<MeshDrawResource> _draws, ResT<LocalShadowResource> _settings,
			ResT<LocalShadowTargets> _shadows, ResT<LocalLightTargets> _lighting)
		{
			FROST_PROFILER_SCOPE("LocalLightSystem::update", 0xff66aadd);
			if (0 == _frame->width || 0 == _frame->height || 0 == _local->count) { return; }
			bgfx::setViewRect(kRenderPassLocalLight, 0, 0, _frame->width, _frame->height);
			bgfx::setViewFrameBuffer(kRenderPassLocalLight, _targets->direct);
			bgfx::setViewClear(kRenderPassLocalLight, BGFX_CLEAR_NONE);
			bgfx::setViewTransform(kRenderPassLocalLight, NULL, NULL);
			float viewProjection[16];
			mtxMul(viewProjection, _frame->view, _frame->projection);
			for (uint32_t ii = 0; ii < _local->count; ++ii)
			{
				const LocalLight& light = *_local->lights.getPtr(ii);
				if (!light.visible || max(light.parameters.colorType[0], max(light.parameters.colorType[1], light.parameters.colorType[2])) <= 0.0f) { continue; }
				LocalLightParameters parameters = light.parameters;
				parameters.shadow[0] = float(light.slot - (light.parameters.colorType[3] == 1.0f ? _shadows->points : 0));
				parameters.shadow[1] = max(0.0f, _settings->depthBias);
				parameters.shadow[2] = max(0.0f, _settings->normalBias);
				parameters.shadow[3] = 1.0f / float(_shadows->resolution);
				// A projected range box bounds the fullscreen triangle; the shader clips the volume.
				float x0 = 1.0f, y0 = 1.0f, x1 = -1.0f, y1 = -1.0f;
				bool full = false;
				for (uint8_t corner = 0; corner < 8; ++corner)
				{
					float point[4] = { light.parameters.positionRange[0], light.parameters.positionRange[1], light.parameters.positionRange[2], 1.0f };
					for (uint8_t axis = 0; axis < 3; ++axis)
					{
						float offset = light.parameters.positionRange[3];
						if (0 == (corner & (1 << axis))) { offset = -offset; }
						point[axis] += offset;
					}
					float clip[4];
					vec4MulMtx(clip, point, viewProjection);
					if (clip[3] <= 0.0f) { full = true; break; }
					const float x = clip[0] / clip[3], y = -clip[1] / clip[3];
					x0 = min(x0, x); y0 = min(y0, y); x1 = max(x1, x); y1 = max(y1, y);
				}
				if (full) { x0 = y0 = -1.0f; x1 = y1 = 1.0f; }
				const uint16_t x = uint16_t(clamp((x0 * 0.5f + 0.5f) * _frame->width, 0.0f, float(_frame->width)));
				const uint16_t y = uint16_t(clamp((y0 * 0.5f + 0.5f) * _frame->height, 0.0f, float(_frame->height)));
				const uint16_t right = uint16_t(clamp(ceil((x1 * 0.5f + 0.5f) * _frame->width), 0.0f, float(_frame->width)));
				const uint16_t bottom = uint16_t(clamp(ceil((y1 * 0.5f + 0.5f) * _frame->height), 0.0f, float(_frame->height)));
				if (right <= x || bottom <= y) { continue; }
				bgfx::setScissor(x, y, right - x, bottom - y);
				LightSystem::bindScene(*_frame, *_targets, *_light);
				bgfx::setTexture(6, _lighting->pointSampler, _shadows->point);
				bgfx::setTexture(7, _lighting->spotSampler, _shadows->spot);
				bgfx::setTexture(8, _lighting->staticPointSampler, _shadows->staticPoint);
				bgfx::setTexture(9, _lighting->staticSpotSampler, _shadows->staticSpot);
				bgfx::setUniform(_lighting->parameters, &parameters, 7);
				bgfx::setUniform(_lighting->projection, light.projection);
				fullscreenTriangle(*_draws);
				bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_ADD);
				bgfx::submit(kRenderPassLocalLight, _lighting->program);
			}
		}

		static void shutdown(ResMutT<LocalLightTargets> _lighting)
		{
			FROST_PROFILER_SCOPE("LocalLightSystem::shutdown", 0xff66aadd);
			bgfx::destroy(_lighting->program);
			bgfx::destroy(_lighting->parameters); bgfx::destroy(_lighting->projection);
			bgfx::destroy(_lighting->pointSampler); bgfx::destroy(_lighting->spotSampler);
			bgfx::destroy(_lighting->staticPointSampler); bgfx::destroy(_lighting->staticSpotSampler);
		}
	};

} // namespace frost

#endif // FROST_GRAPHICS_PASS_LIGHT_H
