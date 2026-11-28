/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_GRAPHICS_P_H_HEADER_GUARD
#define FROST_PLUGIN_GRAPHICS_P_H_HEADER_GUARD

#include <frost/profiler.h>
#include <graphics/plugin.h>
#include <device/device.h>

#include <frost/bounds.h>
#include <frost/bufferstorage.h>
#include <frost/sort.h>
#include <algorithm>
#include <vector>

#include "assets.h"

namespace frost
{
	static bool getMeshTransform(float* _matrix, const TransformComponent* _transform)
	{
		mtxIdentity(_matrix);
		if (NULL == _transform) { return true; }
		const Vec3& scale = _transform->scale;
		if (0.0f == scale.x || 0.0f == scale.y || 0.0f == scale.z) { return false; }
		const Quaternion rotation = normalize(_transform->rotation);
		store(&_matrix[0], mul(toXAxis(rotation), scale.x));
		store(&_matrix[4], mul(toYAxis(rotation), scale.y));
		store(&_matrix[8], mul(toZAxis(rotation), scale.z));
		store(&_matrix[12], _transform->position);
		return true;
	}

	static const MaterialRef& getMeshMaterial(const MeshRef& _mesh, uint16_t _slot)
	{
		return *_mesh.materials[_slot].material;
	}


} // namespace frost

// Renderer
#include "vs_deferred_geom.bin.h"
#include "vs_deferred_geom_instanced.bin.h"
#include "fs_deferred_geom.bin.h"
#include "vs_deferred_light.bin.h"
#include "fs_deferred_light.bin.h"
#include "vs_sky.bin.h"
#include "cs_sky_capture.bin.h"
#include "cs_atmosphere_transmittance.bin.h"
#include "cs_atmosphere_multiple_scattering.bin.h"
#include "cs_atmosphere_sky_view.bin.h"
#include "fs_sky_atmosphere.bin.h"
#include "fs_emissive.bin.h"
#include "vs_deferred_combine.bin.h"
#include "fs_deferred_combine.bin.h"
#include "vs_shadow.bin.h"
#include "vs_shadow_instanced.bin.h"
#include "fs_shadow.bin.h"
#include "fs_shadow_masked.bin.h"

#include "vs_local_shadow.bin.h"
#include "vs_local_shadow_instanced.bin.h"
#include "fs_local_shadow.bin.h"
#include "fs_local_shadow_masked.bin.h"
#include "cs_local_shadow_copy.bin.h"
#include "fs_local_light.bin.h"

#include <bgfx/embedded_shader.h>

namespace frost
{
	constexpr uint8_t kMaxLocalShadows = 30;
	constexpr bgfx::ViewId kRenderPassGeometry = 0;
	constexpr bgfx::ViewId kRenderPassShadow = kRenderPassGeometry + 1;
	constexpr bgfx::ViewId kRenderPassStaticLocalShadow = kRenderPassShadow + 1;
	constexpr bgfx::ViewId kRenderPassStaticShadowCopy = kRenderPassStaticLocalShadow + 1;
	constexpr bgfx::ViewId kRenderPassLocalShadow = kRenderPassStaticShadowCopy + 1;
	constexpr bgfx::ViewId kRenderPassLight = kRenderPassLocalShadow + 1;
	constexpr bgfx::ViewId kRenderPassLocalLight = kRenderPassLight + 1;
	constexpr bgfx::ViewId kRenderPassSkyAtmosphere = kRenderPassLocalLight + 1;
	constexpr bgfx::ViewId kRenderPassSkyCapture = kRenderPassSkyAtmosphere + 1;
	constexpr bgfx::ViewId kRenderPassToneMap = kRenderPassSkyCapture + 1;

	static const bgfx::EmbeddedShader s_embeddedShaders[] =
	{
		BGFX_EMBEDDED_SHADER(vs_deferred_geom),
		BGFX_EMBEDDED_SHADER(vs_deferred_geom_instanced),
		BGFX_EMBEDDED_SHADER(fs_deferred_geom),
		BGFX_EMBEDDED_SHADER(vs_deferred_light),
		BGFX_EMBEDDED_SHADER(fs_deferred_light),
		BGFX_EMBEDDED_SHADER(vs_sky),
		BGFX_EMBEDDED_SHADER(cs_sky_capture),
		BGFX_EMBEDDED_SHADER(cs_atmosphere_transmittance),
		BGFX_EMBEDDED_SHADER(cs_atmosphere_multiple_scattering),
		BGFX_EMBEDDED_SHADER(cs_atmosphere_sky_view),
		BGFX_EMBEDDED_SHADER(fs_sky_atmosphere),
		BGFX_EMBEDDED_SHADER(fs_emissive),
		BGFX_EMBEDDED_SHADER(vs_deferred_combine),
		BGFX_EMBEDDED_SHADER(fs_deferred_combine),
		BGFX_EMBEDDED_SHADER(vs_shadow),
		BGFX_EMBEDDED_SHADER(vs_shadow_instanced),
		BGFX_EMBEDDED_SHADER(fs_shadow),
		BGFX_EMBEDDED_SHADER(fs_shadow_masked),
		BGFX_EMBEDDED_SHADER(vs_local_shadow),
		BGFX_EMBEDDED_SHADER(vs_local_shadow_instanced),
		BGFX_EMBEDDED_SHADER(fs_local_shadow),
		BGFX_EMBEDDED_SHADER(fs_local_shadow_masked),
		BGFX_EMBEDDED_SHADER(cs_local_shadow_copy),
		BGFX_EMBEDDED_SHADER(fs_local_light),
		BGFX_EMBEDDED_SHADER_END()
	};

} // namespace frost


namespace frost
{
	static bgfx::ProgramHandle createProgram(const char* _vertex, const char* _fragment)
	{
		const auto type = bgfx::getRendererType();
		const auto program = bgfx::createProgram(bgfx::createEmbeddedShader(s_embeddedShaders, type, _vertex),
			bgfx::createEmbeddedShader(s_embeddedShaders, type, _fragment), true);
		return program;
	}

	static void cubeView(float* _view, const Vec3& _position, uint8_t _face)
	{
		static const Vec3 directions[] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
		static const Vec3 ups[] = { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 }, { 0, 1, 0 }, { 0, 1, 0 } };
		mtxLookAt(_view, _position, add(_position, directions[_face]), ups[_face]);
	}



	struct RenderFrame
	{
		uint16_t width = 0, height = 0;
		CameraComponent camera;
		Vec3 position = { 0, 0, 0 };
		Quaternion rotation = { 0, 0, 0, 1 };
		float view[16] = {}, projection[16] = {}, inverseViewProjection[16] = {};
		float exposure = 1.0f;
		float cameraPosition[4] = {}, cameraDirection[4] = {};
		Plane frustum[6] = { InitNone, InitNone, InitNone, InitNone, InitNone, InitNone };
	};

	struct WorldTransform
	{
		float matrix[16];
		Quaternion rotation = { 0, 0, 0, 1 };
		uint64_t frame = 0;
		uint32_t generation = 0;
		bool valid = false;
	};
	struct TransformResource
	{
		TransformResource() = default;
		TransformResource(TransformResource&& _other) : frame(_other.frame) { entries = frost::move(_other.entries); }
		DynamicStorageT<WorldTransform> entries;
		uint64_t frame = 0;
	};
	struct TransformSystem
	{
		static void startup(World& _world, ResMutT<TransformResource> _transforms)
		{
			FROST_PROFILER_SCOPE("TransformSystem::startup", 0xff66aadd);

			_transforms->entries.setAllocator(_world.getAllocator());
		}
		static void update(ResMutT<TransformResource> _transforms)
		{
			FROST_PROFILER_SCOPE("TransformSystem::update", 0xff66aadd);

			++_transforms->frame;
		}
	};

	static bool worldTransform(float* _matrix, const World& _world, Entity _entity, TransformResource& _cache)
	{
		if (_entity.idx >= _cache.entries.getCapacity())
		{
			const uint32_t previous = _cache.entries.getCapacity();
			_cache.entries.setCapacity(max(_entity.idx + 1, max(128u, previous * 2)), previous);
			for (uint32_t ii = previous; ii < _cache.entries.getCapacity(); ++ii) { FROST_PLACEMENT_NEW(_cache.entries.getPtr(ii), WorldTransform)(); }
		}
		const WorldTransform& cached = *_cache.entries.getPtr(_entity.idx);
		if (cached.frame == _cache.frame && cached.generation == _entity.generation)
		{
			memCopy(_matrix, cached.matrix, sizeof(cached.matrix));
			return cached.valid;
		}
		float local[16], parentMatrix[16];
		const TransformComponent* transform = _world.get<TransformComponent>(_entity);
		Quaternion rotation = NULL != transform ? normalize(transform->rotation) : Quaternion{ 0, 0, 0, 1 };
		bool valid = getMeshTransform(local, _world.get<TransformComponent>(_entity));
		const Entity parent = _world.getParent(_entity);
		if (_world.contains(parent))
		{
			valid = worldTransform(parentMatrix, _world, parent, _cache) && valid;
			mtxMul(_matrix, local, parentMatrix);
			rotation = normalize(mul(_cache.entries.getPtr(parent.idx)->rotation, rotation));
		}
		else { memCopy(_matrix, local, sizeof(local)); }
		// Resolving the parent can grow the storage, so acquire this entry afterwards.
		WorldTransform& entry = *_cache.entries.getPtr(_entity.idx);
		memCopy(entry.matrix, _matrix, sizeof(entry.matrix));
		entry.rotation = rotation;
		entry.frame = _cache.frame;
		entry.generation = _entity.generation;
		entry.valid = valid;
		return valid;
	}

	struct RenderFrameSystem
	{
		static void update(World& _world, ResT<DisplayResource> _display, ResT<ActiveCameraResource> _active,
			QueryT<const CameraComponent&, const TransformComponent&> _cameras, ResMutT<TransformResource> _transforms, ResMutT<RenderFrame> _frame)
		{
			FROST_PROFILER_SCOPE("RenderFrameSystem::update", 0xff66aadd);

			_frame->width = uint16_t(_display->width);
			_frame->height = uint16_t(_display->height);
			if (0 == _frame->width || 0 == _frame->height) { return; }
			_cameras.get(_active->entity, [&](const CameraComponent& _camera, const TransformComponent&)
			{
				float model[16];
				worldTransform(model, _world, _active->entity, *_transforms);
				_frame->position = { model[12], model[13], model[14] };
				_frame->rotation = _transforms->entries.getPtr(_active->entity.idx)->rotation;
				_frame->camera = _camera;
				mtxFromQuaternion(_frame->view, _frame->rotation, _frame->position);
				const float aspect = float(_frame->width) / float(_frame->height);
				const bool homogeneous = bgfx::getCaps()->homogeneousDepth;
				if (CameraProjection::Orthographic == _camera.projection)
				{
					const float half = _camera.orthographicHeight * 0.5f;
					mtxOrtho(_frame->projection, -half * aspect, half * aspect, -half, half,
						_camera.nearPlane, _camera.farPlane, 0.0f, homogeneous);
				}
				else { mtxProj(_frame->projection, _camera.fov, aspect, _camera.nearPlane, _camera.farPlane, homogeneous); }
				float viewProjection[16];
				mtxMul(viewProjection, _frame->view, _frame->projection);
				mtxInverse(_frame->inverseViewProjection, viewProjection);
				buildFrustumPlanes(_frame->frustum, viewProjection, homogeneous);
				store(_frame->cameraPosition, _frame->position);
				_frame->cameraPosition[3] = CameraProjection::Orthographic == _camera.projection ? 1.0f : 0.0f;
				store(_frame->cameraDirection, toZAxis(normalize(_frame->rotation)));
				_frame->exposure = exp2(clamp(_camera.exposure, -20.0f, 20.0f));
			});
		}
	};

	static Vec3 directionalLightDirection(World& _world, Entity _entity, TransformResource& _transforms)
	{
		float matrix[16];
		worldTransform(matrix, _world, _entity, _transforms);
		return mul(toZAxis(_transforms.entries.getPtr(_entity.idx)->rotation), -1.0f);
	}

	struct DirectionalLight
	{
		Entity entity;
		DirectionalLightComponent component;
		Vec3 direction = { 0, 1, 0 };
		bool seen = false;
	};
	struct DirectionalLightResource
	{
		std::vector<DirectionalLight> lights;
	};
	static const DirectionalLight* findDirectionalLight(const DirectionalLightResource& _lights, Entity _entity)
	{
		for (const auto& light : _lights.lights) { if (light.entity == _entity) { return &light; } }
		return NULL;
	}

	static Aabb transformBounds(const Aabb& _bounds, const float* _matrix)
	{
		const Vec3 center = mul(getCenter(_bounds), _matrix);
		const Vec3 extents = getExtents(_bounds);
		const Vec3 x = { _matrix[0], _matrix[1], _matrix[2] };
		const Vec3 y = { _matrix[4], _matrix[5], _matrix[6] };
		const Vec3 z = { _matrix[8], _matrix[9], _matrix[10] };
		const Vec3 radius = add(add(mul(abs(x), extents.x), mul(abs(y), extents.y)), mul(abs(z), extents.z));
		return { sub(center, radius), add(center, radius) };
	}

	static bool visibleBounds(const Aabb& _bounds, const Plane* _planes)
	{
		const Vec3 center = getCenter(_bounds);
		const Vec3 extents = getExtents(_bounds);
		for (uint8_t ii = 0; ii < 6; ++ii)
		{
			const Plane& plane = _planes[ii];
			if (dot(plane.normal, center) + plane.dist + dot(abs(plane.normal), extents) < 0.0f)
			{
				return false;
			}
		}
		return true;
	}


	struct MeshRenderItem
	{
		const MeshRef* mesh;
		MeshComponent instance;
		float model[16];
		Aabb bounds;
		float nearDepth, farDepth;
		uint32_t boundsOffset, shadowBoundsOffset;
		uint64_t state;
		uint16_t lod;
		bool visible;
	};
	struct MeshInstanceState
	{
		uint32_t generation = UINT32_MAX, boundsOffset = 0;
		uint16_t mesh = kInvalidHandle, lod = 0;
		bool cached = false;
		float model[16];
		Aabb bounds;
		float radius = 0;
		const MeshRef* asset = NULL;
		uint64_t state = 0;
	};
	struct MeshRenderResource
	{
		MeshRenderResource() = default;
		MeshRenderResource(MeshRenderResource&& _other) : count(_other.count), numBounds(_other.numBounds), numStaticBounds(_other.numStaticBounds), revision(_other.revision), dynamicCasters(_other.dynamicCasters)
		{ items = frost::move(_other.items); lods = frost::move(_other.lods); bounds = frost::move(_other.bounds); staticBounds = frost::move(_other.staticBounds); }
		DynamicStorageT<MeshRenderItem> items;
		DynamicStorageT<MeshInstanceState> lods;
		DynamicStorageT<Aabb> bounds, staticBounds;
		uint32_t count = 0, numBounds = 0, numStaticBounds = 0, revision = UINT32_MAX, dynamicCasters = 0;
	};
	struct MeshRenderSystem
	{
		static void startup(World& _world, ResMutT<MeshRenderResource> _render)
		{
			FROST_PROFILER_SCOPE("MeshRenderSystem::startup", 0xff66aadd);

			_render->items.setAllocator(_world.getAllocator());
			_render->lods.setAllocator(_world.getAllocator());
			_render->bounds.setAllocator(_world.getAllocator());
			_render->staticBounds.setAllocator(_world.getAllocator());
		}
		static void update(World& _world, ResT<RenderFrame> _frame, ResT<GraphicsSettings> _settings,
			QueryT<Entity, const MeshComponent&> _meshes, ResMutT<TransformResource> _transforms,
			ResMutT<MeshRenderResource> _render, ResMutT<GraphicsStatsResource> _stats, ResT<LocalShadowResource> _shadows)
		{
			FROST_PROFILER_SCOPE("MeshRenderSystem::update", 0xff66aadd);

			if (_render->revision != _shadows->revision)
			{
				_render->revision = _shadows->revision; _render->numStaticBounds = 0;
				for (uint32_t ii = 0; ii < _render->lods.getCapacity(); ++ii) { _render->lods.getPtr(ii)->cached = false; }
			}
			_render->count = _render->numBounds = _render->dynamicCasters = 0;
			*_stats = GraphicsStatsResource{};
			_stats->sharedGeometries = s_meshContext->numGeometries;
			_meshes.each([&](Entity _entity, const MeshComponent& _instance)
			{
				if (!isVisible(_world, _entity)) return;
				if (_render->count == _render->items.getCapacity()) { _render->items.setCapacity(max(128u, _render->count * 2), _render->count); }
				MeshRenderItem& item = *_render->items.getPtr(_render->count);
				if (_entity.idx >= _render->lods.getCapacity())
				{
					const uint32_t previous = _render->lods.getCapacity();
					_render->lods.setCapacity(max(_entity.idx + 1, max(128u, previous * 2)), previous);
					for (uint32_t ii = previous; ii < _render->lods.getCapacity(); ++ii) { FROST_PLACEMENT_NEW(_render->lods.getPtr(ii), MeshInstanceState)(); }
				}
				MeshInstanceState& state = *_render->lods.getPtr(_entity.idx);
				if (state.generation != _entity.generation || state.mesh != _instance.handle.idx)
				{ state = {}; state.generation = _entity.generation; state.mesh = _instance.handle.idx; state.asset = getMeshRef(_instance.handle); }
				const MeshRef* mesh = state.asset;
				item.mesh = mesh; item.instance = _instance;
				if (!_instance.isStatic || !state.cached)
				{
					if (!worldTransform(state.model, _world, _entity, *_transforms)) { return; }
					state.bounds = transformBounds(mesh->geometry->bounds, state.model);
					state.radius = length(getExtents(state.bounds));
					const Vec3 x = { state.model[0], state.model[1], state.model[2] };
					const Vec3 y = { state.model[4], state.model[5], state.model[6] };
					const Vec3 z = { state.model[8], state.model[9], state.model[10] };
					state.state = dot(cross(x, y), z) < 0.0f ? BGFX_STATE_FRONT_CCW : 0;
					state.cached = _instance.isStatic;
					if (_instance.isStatic)
					{
						state.boundsOffset = _render->numStaticBounds;
						for (uint16_t level = 0; level < mesh->numLods; ++level)
						{
							const MeshLod& lod = mesh->lods[level];
							const uint32_t required = _render->numStaticBounds + lod.numSections;
							if (required > _render->staticBounds.getCapacity()) { _render->staticBounds.setCapacity(max(required, max(128u, _render->numStaticBounds * 2)), _render->numStaticBounds); }
							for (uint32_t ii = 0; ii < lod.numSections; ++ii) { *_render->staticBounds.getPtr(_render->numStaticBounds++) = transformBounds(lod.sections[ii].bounds, state.model); }
						}
					}
				}
				memCopy(item.model, state.model, sizeof(item.model)); item.bounds = state.bounds; item.state = state.state;
				item.visible = visibleBounds(item.bounds, _frame->frustum);
				const Aabb viewBounds = transformBounds(item.bounds, _frame->view);
				item.nearDepth = viewBounds.min.z; item.farDepth = viewBounds.max.z;
				state.lod = min(state.lod, uint16_t(mesh->numLods - 1));
				if (!_settings->lods) { state.lod = 0; }
				else
				{
					float pixels = state.radius * abs(_frame->projection[5]) * float(_frame->height);
					if (_frame->cameraPosition[3] < 0.5f) { pixels /= max(0.001f, item.nearDepth); }
					const float threshold = max(1.0f, _settings->lodPixels);
					while (state.lod + 1 < mesh->numLods && pixels < threshold * exp2(-float(state.lod)) * 0.85f) { ++state.lod; }
					while (state.lod > 0 && pixels > threshold * exp2(1.0f - float(state.lod)) * 1.15f) { --state.lod; }
				}
				item.lod = state.lod;
				const auto appendBounds = [&](uint16_t _lod)
				{
					if (_instance.isStatic)
					{
						return state.boundsOffset + mesh->lods[_lod].boundsOffset;
					}
					const uint32_t offset = _render->numBounds;
					const MeshLod& lod = mesh->lods[_lod];
					const uint32_t required = offset + lod.numSections;
					if (required > _render->bounds.getCapacity()) { _render->bounds.setCapacity(max(required, max(128u, _render->numBounds * 2)), _render->numBounds); }
					for (uint32_t group = 0; group < lod.numSections; ++group)
					{
						*_render->bounds.getPtr(_render->numBounds++) = transformBounds(lod.sections[group].bounds, item.model);
					}
					return offset;
				};
				item.boundsOffset = appendBounds(item.lod);
				const uint16_t shadowLod = _settings->lods ? mesh->numLods - 1 : 0;
				item.shadowBoundsOffset = item.boundsOffset;
				if (_instance.castShadows && shadowLod != item.lod) { item.shadowBoundsOffset = appendBounds(shadowLod); }
				if (!_instance.isStatic && _instance.castShadows) { ++_render->dynamicCasters; }
				++_render->count;
				++_stats->meshes;
				if (item.visible) { ++_stats->visibleMeshes; }
			});
		}
	};

	struct MeshDraw
	{
		const MeshSection* group;
		const MaterialRef* material;
		const float* model;
		uint64_t state;
		uint32_t batch;
		uint8_t view;
	};
	struct MeshDrawResource
	{
		MeshDrawResource() = default;
		MeshDrawResource(MeshDrawResource&& _other) : count(_other.count), fullscreen(_other.fullscreen) { draws = frost::move(_other.draws); viewBounds = frost::move(_other.viewBounds); }
		DynamicStorageT<MeshDraw> draws;
		DynamicStorageT<Aabb> viewBounds;
		uint32_t count = 0;
		bgfx::VertexBufferHandle fullscreen = BGFX_INVALID_HANDLE;
	};
	struct MeshDrawSystem
	{
		static void startup(World& _world, ResMutT<MeshDrawResource> _draws)
		{
			FROST_PROFILER_SCOPE("MeshDrawSystem::startup", 0xff66aadd);
			_draws->draws.setAllocator(_world.getAllocator());
			_draws->viewBounds.setAllocator(_world.getAllocator());
			bgfx::setPaletteColor(0, UINT32_C(0x00000000));
			struct Vertex { float x, y, z, u, v; };
			Vertex vertices[] = { { -1, 1, 0, 0, 0 }, { 3, 1, 0, 2, 0 }, { -1, -3, 0, 0, 2 } };
			if (bgfx::getCaps()->originBottomLeft) { for (Vertex& vertex : vertices) { vertex.v = 1.0f - vertex.v; } }
			bgfx::VertexLayout layout;
			layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
				.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).end();
			_draws->fullscreen = bgfx::createVertexBuffer(bgfx::copy(vertices, sizeof(vertices)), layout);
		}
		static void shutdown(ResMutT<MeshDrawResource> _draws) { bgfx::destroy(_draws->fullscreen); }
	};
	static void fullscreenTriangle(const MeshDrawResource& _draws) { bgfx::setVertexBuffer(0, _draws.fullscreen); }
	enum class ShadowCasters { All, Static, Dynamic };

	struct MeshView
	{
		const Plane* frustum = NULL;
		const Aabb* bounds = NULL;
		bool enabled = true;
	};
	struct MeshPass
	{
		bgfx::ViewId view;
		bgfx::ProgramHandle programs[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::ProgramHandle instancedPrograms[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		uint64_t state = 0;
		const float* cullView = NULL; // Common coordinate space for every view in the pass.
		const Aabb* itemBounds = NULL;
		bool depthOnly = false;
		ShadowCasters casters = ShadowCasters::All;
		void (*bind)(const void*, uint8_t) = NULL;
		const void* data = NULL;
	};

	static void gatherMeshes(const MeshRenderResource& _render, MeshDrawResource& _draws, const MeshPass& _pass,
		const MeshView* _views, uint8_t _numViews, const GraphicsSettings& _settings, MeshPassStats& _stats)
	{
		FROST_PROFILER_SCOPE("gatherMeshes", 0xff66aadd);

		_draws.count = 0;
		for (uint32_t ii = 0; ii < _render.count; ++ii)
		{
			const MeshRenderItem& item = *_render.items.getPtr(ii);
			if (_pass.depthOnly && (!item.instance.castShadows
				|| (_pass.casters == ShadowCasters::Static && !item.instance.isStatic)
				|| (_pass.casters == ShadowCasters::Dynamic && item.instance.isStatic))) { continue; }
			const uint16_t lodIndex = _pass.depthOnly ? (_settings.lods ? item.mesh->numLods - 1 : 0) : item.lod;
			const MeshLod& lod = item.mesh->lods[lodIndex];
			const uint32_t boundsOffset = _pass.depthOnly ? item.shadowBoundsOffset : item.boundsOffset;
			const Aabb itemBounds = NULL != _pass.itemBounds ? _pass.itemBounds[ii]
				: NULL != _pass.cullView ? transformBounds(item.bounds, _pass.cullView) : item.bounds;
			uint8_t visibleViews = 0;
			for (uint8_t ii = 0; ii < _numViews; ++ii)
			{
				const MeshView& view = _views[ii];
				if (!view.enabled) { continue; }
				if (_settings.frustumCulling && ((NULL != view.frustum && !visibleBounds(itemBounds, view.frustum))
					|| (NULL != view.bounds && !overlap(itemBounds, *view.bounds)))) { _stats.culled += lod.numSections; continue; }
				visibleViews |= uint8_t(1 << ii);
			}
			if (0 == visibleViews) { continue; }
			for (uint32_t groupIndex = 0; groupIndex < lod.numSections; ++groupIndex)
			{
				const MeshSection& group = lod.sections[groupIndex];
				const MaterialRef& material = getMeshMaterial(*item.mesh, group.materialSlot);
				const Aabb& worldBounds = *(item.instance.isStatic ? _render.staticBounds : _render.bounds).getPtr(boundsOffset + groupIndex);
				const Aabb sectionBounds = NULL != _pass.cullView ? transformBounds(worldBounds, _pass.cullView) : worldBounds;
				for (uint8_t viewIndex = 0; viewIndex < _numViews; ++viewIndex)
				{
					if (0 == (visibleViews & (1 << viewIndex))) { continue; }
					const MeshView& view = _views[viewIndex];
					if (_settings.frustumCulling && ((NULL != view.frustum && !visibleBounds(sectionBounds, view.frustum))
						|| (NULL != view.bounds && !overlap(sectionBounds, *view.bounds)))) { ++_stats.culled; continue; }
					if (_draws.count == _draws.draws.getCapacity()) { _draws.draws.setCapacity(max(128u, _draws.count * 2), _draws.count); }
					MeshDraw& draw = *_draws.draws.getPtr(_draws.count++);
					draw.group = &group;
					draw.material = _pass.depthOnly && !material.masked ? NULL : &material;
					draw.model = item.model;
					draw.state = material.state | item.state | _pass.state;
					draw.batch = NULL == draw.material ? 0 : (_pass.depthOnly ? material.shadowBatch : material.batch);
					draw.view = viewIndex;
				}
			}
		}
	}

	static void bindMaterial(const MaterialRef& _material, const MaterialUniforms& _uniforms, bool _shadow = false)
	{
		const uint8_t count = _shadow ? 1 : MaterialTexture::Count;
		for (uint8_t ii = 0; ii < count; ++ii)
		{
			const bgfx::TextureHandle texture = _material.textures[ii];
			const bgfx::TextureHandle fallback = MaterialTexture::Normal == ii ? s_textureContext->normal : s_textureContext->white;
			bgfx::setTexture(ii, _uniforms.samplers[ii], bgfx::isValid(texture) ? texture : fallback, _material.samplers[ii]);
		}
		bgfx::setUniform(_uniforms.u_materialBaseColor, _material.desc.baseColor);
		bgfx::setUniform(_uniforms.u_materialEmissive, _material.emissive);
		if (!_shadow)
		{
			bgfx::setUniform(_uniforms.u_materialParameters, _material.parameters);
			bgfx::setUniform(_uniforms.u_materialFlags, _material.flags);
		}
	}

	static int32_t compareMeshDraws(const void* _lhs, const void* _rhs)
	{
		const MeshDraw& a = *(const MeshDraw*)_lhs;
		const MeshDraw& b = *(const MeshDraw*)_rhs;
		if (a.view != b.view) { return compareAscending<uint8_t>(&a.view, &b.view); }
		if (a.group != b.group) { const uintptr_t x = uintptr_t(a.group), y = uintptr_t(b.group); return compareAscending<uintptr_t>(&x, &y); }
		if (a.state != b.state) { return compareAscending<uint64_t>(&a.state, &b.state); }
		return compareAscending<uint32_t>(&a.batch, &b.batch);
	}
	static void submitMeshes(MeshDrawResource& _draws, const MaterialUniforms& _uniforms,
		const MeshPass& _pass, const GraphicsSettings& _settings, MeshPassStats& _stats)
	{
		FROST_PROFILER_SCOPE("submitMeshes", 0xff66aadd);

		{
			FROST_PROFILER_SCOPE("Sort draw list", 0xff99aadd);
			// bgfx sorts submitted calls; this grouping creates our instanced draws first.
			if (_settings.instancing && _draws.count > 1)
			{
				std::ranges::sort(_draws.draws.getPtr(), _draws.draws.getPtr() + _draws.count,
					[](const MeshDraw& a, const MeshDraw& b) { return compareMeshDraws(&a, &b) < 0; });
			}
		}
		FROST_PROFILER_SCOPE("Encode draw batches", 0xff99aadd);
		for (uint32_t begin = 0; begin < _draws.count;)
		{
			const MeshDraw& draw = *_draws.draws.getPtr(begin);
			uint32_t end = begin + 1;
			while (end < _draws.count && 0 == compareMeshDraws(&draw, _draws.draws.getPtr(end))) { ++end; }
			const uint8_t variant = _pass.depthOnly && NULL != draw.material ? 1 : 0;
			while (begin < end)
			{
				uint32_t count = 1;
				bgfx::InstanceDataBuffer instances;
				if (_settings.instancing && bgfx::isValid(_pass.instancedPrograms[variant]))
				{
					// Fullscreen draws use a persistent vertex buffer, so no transient reservation is needed.
					count = max(1u, bgfx::getAvailInstanceDataBuffer(end - begin, 64));
				}
				if (count > 1)
				{
					bgfx::allocInstanceDataBuffer(&instances, count, 64);
					for (uint32_t ii = 0; ii < count; ++ii) { memCopy(instances.data + ii * 64, _draws.draws.getPtr(begin + ii)->model, 64); }
				}
				if (NULL != _pass.bind) { _pass.bind(_pass.data, draw.view); }
				if (NULL != draw.material) { bindMaterial(*draw.material, _uniforms, _pass.depthOnly); }
				bgfx::setVertexBuffer(0, draw.group->vertexBuffer);
				bgfx::setIndexBuffer(draw.group->indexBuffer, 0, draw.group->numIndices);
				bgfx::ProgramHandle program = _pass.programs[variant];
				if (count > 1) { bgfx::setInstanceDataBuffer(&instances); program = _pass.instancedPrograms[variant]; }
				else { bgfx::setTransform(_draws.draws.getPtr(begin)->model); }
				bgfx::setState(draw.state);
				bgfx::submit(_pass.view, program);
				++_stats.draws;
				_stats.instances += count;
				_stats.triangles += uint64_t(count) * draw.group->numIndices / 3;
				if (NULL != draw.material && draw.material->masked) { ++_stats.masked; }
				begin += count;
			}
		}
	}

	struct DirectionalShadowTargets
	{
		bgfx::ProgramHandle programs[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::ProgramHandle instancedPrograms[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::TextureHandle atlas = BGFX_INVALID_HANDLE;
		bgfx::FrameBufferHandle target = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_shadowViewProjection = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_shadowTile = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_shadowMatrix = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_shadowSplits = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_shadowTexels = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_shadowParameters = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_shadowInfo = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_shadowDirection = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_sceneView = BGFX_INVALID_HANDLE;
		float matrices[4][16] = {};
		float splits[4] = {};
		float texels[4] = {};
		float direction[4] = {};
		uint16_t resolution = 0;
		bool active = false;
	};

	static void bindShadows(const DirectionalShadowTargets& _shadows, const DirectionalShadowResource& _settings,
		const RenderFrame& _frame, bool _enabled)
	{
		bgfx::setTexture(5, _shadows.sampler, _shadows.atlas);
		const float parameters[] = { max(0.0f, _settings.depthBias), max(0.0f, _settings.normalBias),
			clamp(_settings.blend, 0.0f, 0.3f), max(0.0f, _settings.filterRadius) };
		const float info[] = { 1.0f / float(_shadows.resolution), _shadows.splits[3],
			_shadows.active && _enabled ? 1.0f : 0.0f, 0.0f };
		bgfx::setUniform(_shadows.u_shadowMatrix, _shadows.matrices, 4);
		bgfx::setUniform(_shadows.u_shadowSplits, _shadows.splits);
		bgfx::setUniform(_shadows.u_shadowTexels, _shadows.texels);
		bgfx::setUniform(_shadows.u_shadowDirection, _shadows.direction);
		bgfx::setUniform(_shadows.u_shadowParameters, parameters);
		bgfx::setUniform(_shadows.u_shadowInfo, info);
		bgfx::setUniform(_shadows.u_sceneView, _frame.view);
	}


	struct GBuffer
	{
		enum Enum { Color, NormalCoverage, Depth, MetallicRoughnessAO, Emissive, Count };
	};
	struct SceneTargets
	{
		bgfx::TextureHandle textures[GBuffer::Count] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::TextureHandle color = BGFX_INVALID_HANDLE;
		bgfx::FrameBufferHandle geometry = BGFX_INVALID_HANDLE, lighting = BGFX_INVALID_HANDLE;
		uint16_t width = 0, height = 0;
	};

	struct LocalLightParameters
	{
		float positionRange[4] = {}, colorType[4] = {}, directionCone[4] = {}, rightWidth[4] = {};
		float upHeight[4] = {}, shape[4] = {}, shadow[4] = {};
	};
	static_assert(sizeof(LocalLightParameters) == 7 * 4 * sizeof(float), "Local light shader layout must match seven vec4s.");
	struct LocalLight
	{
		LocalLightParameters parameters;
		Entity entity;
		bool visible = false, cacheShadows = true;
		float projection[16] = {};
		bool castShadows = true;
		int16_t slot = -1;
	};
	struct LocalLightResource
	{
		LocalLightResource() = default;
		LocalLightResource(LocalLightResource&& _other) : count(_other.count) { lights = frost::move(_other.lights); }
		DynamicStorageT<LocalLight> lights;
		uint32_t count = 0;
	};
	struct LocalShadowEntry
	{
		Entity entity;
		LocalLightParameters source;
		uint8_t type = 0;
		bool captured = false;
	};
	struct LocalShadowTargets
	{
		bgfx::ProgramHandle programs[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::ProgramHandle instanced[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::ProgramHandle copy = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle parameters = BGFX_INVALID_HANDLE, camera = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle copyParameters = BGFX_INVALID_HANDLE, copyTypes = BGFX_INVALID_HANDLE, atlasSampler = BGFX_INVALID_HANDLE;
		bgfx::TextureHandle point = BGFX_INVALID_HANDLE, spot = BGFX_INVALID_HANDLE, atlas = BGFX_INVALID_HANDLE;
		bgfx::TextureHandle staticPoint = BGFX_INVALID_HANDLE, staticSpot = BGFX_INVALID_HANDLE;
		LocalShadowEntry entries[kMaxLocalShadows];
		uint32_t revision = 0;
		float nearPlane = 0.0f;
		bool lods = true;
		bgfx::FrameBufferHandle target = BGFX_INVALID_HANDLE;
		uint16_t resolution = 0, points = 0, spots = 0, columns = 1, rows = 1;
	};

} // namespace frost

#endif // FROST_PLUGIN_GRAPHICS_P_H_HEADER_GUARD
