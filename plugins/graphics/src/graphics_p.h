/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_GRAPHICS_P_H_HEADER_GUARD
#define FROST_PLUGIN_GRAPHICS_P_H_HEADER_GUARD

#include <frost/profiler.h>
#include <frost/thread.h>
#include <frost/os.h>
#include <graphics/plugin.h>
#include <device/device.h>

#include <frost/bounds.h>
#include <frost/bufferstorage.h>
#include <frost/sort.h>
#include <algorithm>
#include <vector>

#include "assets.h"
#include "bvh.h"
#include <frost/timer.h>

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
#include "fs_lighting.bin.h"
#include "fs_bloom_downsample.bin.h"
#include "fs_bloom_upsample.bin.h"
#include "vs_debug_density.bin.h"
#include "vs_debug_density_instanced.bin.h"
#include "fs_debug_density.bin.h"
#include "cs_debug_budget.bin.h"
#include "fs_debug_view.bin.h"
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
#include "cs_ray_query.bin.h"
#include "cs_ray_debug.bin.h"
#include "fs_local_light.bin.h"
#include "cs_ddgi_relocate.bin.h"
#include "cs_ddgi_trace.bin.h"
#include "cs_ddgi_blend.bin.h"
#include "fs_ddgi.bin.h"
#include "vs_ddgi_probe.bin.h"
#include "fs_ddgi_probe.bin.h"
#include "vs_bvh_debug.bin.h"
#include "fs_bvh_debug.bin.h"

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
	constexpr bgfx::ViewId kRenderPassRayUpload = kRenderPassSkyCapture + 1;
	constexpr bgfx::ViewId kRenderPassRay = kRenderPassRayUpload + 1;
	constexpr bgfx::ViewId kRenderPassGiRelocate = kRenderPassRay + 1;
	constexpr bgfx::ViewId kRenderPassGiTrace = kRenderPassGiRelocate + 1;
	constexpr bgfx::ViewId kRenderPassGiBlend = kRenderPassGiTrace + 1;
	constexpr bgfx::ViewId kRenderPassGiLight = kRenderPassGiBlend + 1;
	constexpr bgfx::ViewId kRenderPassComposition = kRenderPassGiLight + 1;
	constexpr bgfx::ViewId kRenderPassSkyBackground = kRenderPassComposition + 1;
	constexpr uint8_t kBloomLevels = 6;
	constexpr bgfx::ViewId kRenderPassBloomDownsample = kRenderPassSkyBackground + 1;
	constexpr bgfx::ViewId kRenderPassBloomUpsample = kRenderPassBloomDownsample + kBloomLevels;
	constexpr bgfx::ViewId kRenderPassGiProbes = kRenderPassBloomUpsample + kBloomLevels - 1;
	constexpr bgfx::ViewId kRenderPassBvh = kRenderPassGiProbes + 1;
	constexpr bgfx::ViewId kRenderPassDebugRays = kRenderPassBvh + 1;
	constexpr bgfx::ViewId kRenderPassDebugDensity = kRenderPassDebugRays + 1;
	constexpr bgfx::ViewId kRenderPassDebugBudget = kRenderPassDebugDensity + 1;
	constexpr bgfx::ViewId kRenderPassDebugView = kRenderPassDebugBudget + 1;
	constexpr bgfx::ViewId kRenderPassDebugVertices = kRenderPassDebugView + 1;
	constexpr bgfx::ViewId kRenderPassToneMap = kRenderPassDebugVertices + 1;

	static const bgfx::EmbeddedShader s_embeddedShaders[] = {
		BGFX_EMBEDDED_SHADER(vs_deferred_geom), BGFX_EMBEDDED_SHADER(vs_deferred_geom_instanced),
		BGFX_EMBEDDED_SHADER(fs_deferred_geom), BGFX_EMBEDDED_SHADER(vs_deferred_light),
		BGFX_EMBEDDED_SHADER(fs_deferred_light), BGFX_EMBEDDED_SHADER(vs_sky),
		BGFX_EMBEDDED_SHADER(cs_sky_capture), BGFX_EMBEDDED_SHADER(cs_atmosphere_transmittance),
		BGFX_EMBEDDED_SHADER(cs_atmosphere_multiple_scattering),
		BGFX_EMBEDDED_SHADER(cs_atmosphere_sky_view), BGFX_EMBEDDED_SHADER(fs_sky_atmosphere),
		BGFX_EMBEDDED_SHADER(fs_bloom_downsample), BGFX_EMBEDDED_SHADER(fs_bloom_upsample),
		BGFX_EMBEDDED_SHADER(fs_lighting), BGFX_EMBEDDED_SHADER(vs_debug_density), BGFX_EMBEDDED_SHADER(vs_debug_density_instanced), BGFX_EMBEDDED_SHADER(fs_debug_density), BGFX_EMBEDDED_SHADER(cs_debug_budget), BGFX_EMBEDDED_SHADER(fs_debug_view), BGFX_EMBEDDED_SHADER(vs_deferred_combine),
		BGFX_EMBEDDED_SHADER(fs_deferred_combine), BGFX_EMBEDDED_SHADER(vs_shadow),
		BGFX_EMBEDDED_SHADER(vs_shadow_instanced), BGFX_EMBEDDED_SHADER(fs_shadow),
		BGFX_EMBEDDED_SHADER(fs_shadow_masked), BGFX_EMBEDDED_SHADER(vs_local_shadow),
		BGFX_EMBEDDED_SHADER(vs_local_shadow_instanced), BGFX_EMBEDDED_SHADER(fs_local_shadow),
		BGFX_EMBEDDED_SHADER(fs_local_shadow_masked), BGFX_EMBEDDED_SHADER(cs_local_shadow_copy),
		BGFX_EMBEDDED_SHADER(cs_ray_query), BGFX_EMBEDDED_SHADER(cs_ray_debug),
		BGFX_EMBEDDED_SHADER(fs_local_light), BGFX_EMBEDDED_SHADER(cs_ddgi_relocate),
		BGFX_EMBEDDED_SHADER(cs_ddgi_trace), BGFX_EMBEDDED_SHADER(cs_ddgi_blend),
		BGFX_EMBEDDED_SHADER(fs_ddgi), BGFX_EMBEDDED_SHADER(vs_ddgi_probe),
		BGFX_EMBEDDED_SHADER(fs_ddgi_probe), BGFX_EMBEDDED_SHADER(vs_bvh_debug),
		BGFX_EMBEDDED_SHADER(fs_bvh_debug), BGFX_EMBEDDED_SHADER_END()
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
		bool valid = getMeshTransform(local, transform);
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

	static bool visibleBounds(const Aabb& _bounds, const Plane* _planes)
	{
		return 0 != classifyBounds(_bounds, _planes);
	}

	static void boundsPlanes(Plane* _planes, const Aabb& _bounds, const float* _matrix)
	{
		for (uint8_t axis = 0; axis < 3; ++axis)
		{
			const Vec3 normal = { _matrix[axis], _matrix[axis + 4], _matrix[axis + 8] };
			_planes[axis * 2] = { normal, _matrix[axis + 12] - boundsAxis(_bounds.min, axis) };
			_planes[axis * 2 + 1] = { neg(normal),
				boundsAxis(_bounds.max, axis) - _matrix[axis + 12] };
		}
	}


	struct MeshBatch
	{
		const MeshSection* group;
		const MaterialRef* material;
		uint64_t state;
		uint32_t batch;
		bool depthOnly;
	};
	static int32_t compareMeshBatches(const MeshBatch& _a, const MeshBatch& _b)
	{
		if (_a.depthOnly != _b.depthOnly) { return _a.depthOnly ? 1 : -1; }
		if (_a.group != _b.group) { const uintptr_t a = uintptr_t(_a.group), b = uintptr_t(_b.group); return compareAscending<uintptr_t>(&a, &b); }
		if (_a.state != _b.state) { return compareAscending<uint64_t>(&_a.state, &_b.state); }
		return compareAscending<uint32_t>(&_a.batch, &_b.batch);
	}
	struct MeshDraw
	{
		uint32_t item;
		uint32_t key; // Cached batch index followed by three view bits.
	};
	struct MeshWorkers
	{
#if FROST_CONFIG_SUPPORTS_THREADING
		struct Worker
		{
			Thread thread;
			Semaphore ready, done;
			void (*run)(void*, uint32_t, uint32_t, uint32_t) = NULL;
			void* data = NULL;
			uint32_t index = 0, begin = 0, end = 0;
		};
		Worker workers[3];
		uint32_t count = 0;
		static int32_t entry(Thread*, void* _data)
		{
			Worker& worker = *static_cast<Worker*>(_data);
			for (;;)
			{
				worker.ready.wait();
				if (NULL == worker.run) { return 0; }
				worker.run(worker.data, worker.index, worker.begin, worker.end);
				worker.done.post();
			}
		}
		void startup(uint32_t _count)
		{
			const uint32_t threads = getHardwareThreads();
			const uint32_t limit = min(3u, min(_count, threads > 2 ? threads - 2 : 0));
			for (; count < limit; ++count)
			{
				workers[count].index = count;
				if (!workers[count].thread.init(entry, &workers[count], 0, "Graphics worker")) { break; }
			}
		}
		void shutdown()
		{
			for (uint32_t ii = 0; ii < count; ++ii) { workers[ii].run = NULL; workers[ii].ready.post(); }
			for (uint32_t ii = 0; ii < count; ++ii) { workers[ii].thread.shutdown(); }
			count = 0;
		}
#else
		void startup(uint32_t) {}
		void shutdown() {}
#endif
		template<typename Fn>
		void run(uint32_t _count, Fn& _fn)
		{
#if FROST_CONFIG_SUPPORTS_THREADING
			if (0 != count && _count >= count + 1)
			{
				for (uint32_t ii = 0; ii < count; ++ii)
				{
					Worker& worker = workers[ii];
					worker.data = &_fn;
					worker.begin = uint32_t(uint64_t(_count) * ii / (count + 1));
					worker.end = uint32_t(uint64_t(_count) * (ii + 1) / (count + 1));
					worker.run = [](void* _data, uint32_t _index, uint32_t _begin, uint32_t _end)
					{ (*static_cast<Fn*>(_data))(_index, _begin, _end); };
					worker.ready.post();
				}
				_fn(count, uint32_t(uint64_t(_count) * count / (count + 1)), _count);
				for (uint32_t ii = 0; ii < count; ++ii) { workers[ii].done.wait(); }
				return;
			}
#endif
			_fn(0, 0, _count);
		}
	};
	struct MeshRenderResource;
	struct MeshDrawResource
	{
		MeshDrawResource() = default;
		MeshDrawResource(MeshDrawResource&& _other)
			: count(_other.count), fullscreen(_other.fullscreen), workers(_other.workers), render(_other.render)
		{
			draws = frost::move(_other.draws);
			batches = std::move(_other.batches); active = std::move(_other.active);
			for (uint32_t ii = 0; ii < 4; ++ii) { lists[ii] = std::move(_other.lists[ii]); }
			_other.workers = NULL;
		}
		struct List { std::vector<MeshDraw> draws; MeshPassStats stats; } lists[4];
		struct Batch { uint32_t offset = 0, count = 0; };
		DynamicStorageT<MeshDraw> draws;
		std::vector<Batch> batches;
		std::vector<uint32_t> active;
		uint32_t count = 0;
		bgfx::VertexBufferHandle fullscreen = BGFX_INVALID_HANDLE;
		MeshWorkers* workers = NULL;
		const MeshRenderResource* render = NULL;
	};
	struct MeshRenderItem
	{
		const MeshRef* mesh;
		Entity entity;
		MeshComponent instance;
		float model[16];
		Aabb bounds;
		float nearDepth, farDepth, radius;
		uint32_t batchOffset;
		uint64_t state;
		uint16_t lod;
		bool visible;
	};
	struct MeshInstanceState
	{
		uint32_t boundsOffset = 0, renderIndex = 0, generation = UINT32_MAX;
		uint16_t mesh = kInvalidHandle, lod = 0;
	};
	struct MeshRenderResource
	{
		MeshRenderResource() = default;
		MeshRenderResource(MeshRenderResource&& _other)
			: count(_other.count), numStatic(_other.numStatic), numBounds(_other.numBounds), numStaticBounds(_other.numStaticBounds),
			  revision(_other.revision), meshRevision(_other.meshRevision), dynamicCasters(_other.dynamicCasters), rebuild(_other.rebuild),
			  casterBounds(_other.casterBounds), staticCasterBounds(_other.staticCasterBounds)
		{
			items = frost::move(_other.items); lods = frost::move(_other.lods);
			bounds = frost::move(_other.bounds); staticBounds = frost::move(_other.staticBounds);
			for (uint8_t ii = 0; ii < 2; ++ii) { trees[ii] = std::move(_other.trees[ii]); inputs[ii] = std::move(_other.inputs[ii]); }
			visible = std::move(_other.visible); dynamic = std::move(_other.dynamic);
			changes = std::move(_other.changes); sceneRevision = _other.sceneRevision;
			batches = std::move(_other.batches); batchIds = std::move(_other.batchIds); batchOffsets = std::move(_other.batchOffsets);
			transforms = _other.transforms; transformSampler = _other.transformSampler;
			transformWidth = _other.transformWidth; transformHeight = _other.transformHeight;
			_other.transforms = BGFX_INVALID_HANDLE; _other.transformSampler = BGFX_INVALID_HANDLE;
		}
		Bvh trees[2]; // Static, dynamic. Leaves refer to entity-indexed instance state.
		std::vector<BvhPrimitive> inputs[2];
		std::vector<uint32_t> visible, batchIds, batchOffsets;
		std::vector<Entity> dynamic;
		std::vector<Aabb> changes;
		std::vector<MeshBatch> batches;
		DynamicStorageT<MeshRenderItem> items;
		DynamicStorageT<MeshInstanceState> lods;
		DynamicStorageT<Aabb> bounds, staticBounds;
		uint32_t count = 0, numStatic = 0, numBounds = 0, numStaticBounds = 0;
		uint32_t revision = UINT32_MAX, meshRevision = UINT32_MAX, dynamicCasters = 0;
		uint32_t sceneRevision = 0;
		bool rebuild = true;
		Aabb casterBounds = emptyBounds(), staticCasterBounds = emptyBounds();
		bgfx::TextureHandle transforms = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle transformSampler = BGFX_INVALID_HANDLE;
		uint16_t transformWidth = 0, transformHeight = 0;
	};
	static void prepareMeshBatches(MeshRenderResource& _render)
	{
		std::vector<MeshBatch> source;
		_render.batchOffsets.assign(s_meshContext->handles->getMaxHandles(), UINT32_MAX);
		for (uint16_t ii = 0; ii < s_meshContext->handles->getNumHandles(); ++ii)
		{
			const uint16_t handle = s_meshContext->handles->getHandleAt(ii);
			const MeshRef& mesh = s_meshContext->refs[handle];
			_render.batchOffsets[handle] = uint32_t(source.size());
			for (uint16_t level = 0; level < mesh.numLods; ++level)
			{
				const MeshLod& lod = mesh.lods[level];
				for (uint32_t group = 0; group < lod.numSections; ++group)
				{
					const MeshSection& section = lod.sections[group];
					const MaterialRef& material = getMeshMaterial(mesh, section.materialSlot);
					for (uint8_t depth = 0; depth < 2; ++depth)
					{
						for (uint8_t mirrored = 0; mirrored < 2; ++mirrored)
						{
							const MaterialRef* binding = depth && !material.masked ? NULL : &material;
							source.push_back({ &section, binding,
								material.state | (mirrored ? BGFX_STATE_FRONT_CCW : 0),
								NULL == binding ? 0 : (depth ? material.shadowBatch : material.batch), 0 != depth });
						}
					}
				}
			}
		}
		std::vector<uint32_t> order(source.size());
		for (uint32_t ii = 0; ii < order.size(); ++ii) { order[ii] = ii; }
		std::ranges::sort(order, [&](uint32_t _a, uint32_t _b) { return compareMeshBatches(source[_a], source[_b]) < 0; });
		_render.batches.clear();
		_render.batchIds.resize(source.size());
		for (uint32_t index : order)
		{
			if (_render.batches.empty() || 0 != compareMeshBatches(_render.batches.back(), source[index]))
			{ _render.batches.push_back(source[index]); }
			_render.batchIds[index] = uint32_t(_render.batches.size() - 1);
		}
	}
	static uint32_t meshBounds(MeshRenderResource& _render, MeshRenderItem& _item, uint16_t _lod)
	{
		const uint32_t offset = _render.lods.getPtr(_item.entity.idx)->boundsOffset + _item.mesh->lods[_lod].boundsOffset;
		if (!_item.instance.isStatic)
		{
			const MeshLod& lod = _item.mesh->lods[_lod];
			for (uint32_t ii = 0; ii < lod.numSections; ++ii)
			{ *_render.bounds.getPtr(offset + ii) = transformBounds(lod.sections[ii].bounds, _item.model); }
		}
		return offset;
	}
	static void uploadMeshTransforms(MeshRenderResource& _render, bool _rebuild)
	{
		if (0 == _render.count) { return; }
		const uint32_t perRow = _render.transformWidth / 4;
		const uint32_t staticRows = (_render.numStatic + perRow - 1) / perRow;
		const uint32_t dynamicCount = _render.count - _render.numStatic;
		const uint32_t dynamicRows = (dynamicCount + perRow - 1) / perRow;
		const uint32_t rows = staticRows + dynamicRows;
		FROST_ASSERT(rows <= bgfx::getCaps()->limits.maxTextureSize, "Mesh transform texture capacity exceeded.");
		if (rows > _render.transformHeight)
		{
			if (bgfx::isValid(_render.transforms)) { bgfx::destroy(_render.transforms); }
			_render.transformHeight = uint16_t(min(nextPow2(rows), uint32_t(bgfx::getCaps()->limits.maxTextureSize)));
			_render.transforms = bgfx::createTexture2D(_render.transformWidth, _render.transformHeight,
				false, 1, bgfx::TextureFormat::RGBA32F, BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			bgfx::setName(_render.transforms, "Mesh transforms");
			_rebuild = true;
		}
		const auto upload = [&](uint32_t _first, uint32_t _count, uint32_t _row, uint32_t _rows)
		{
			if (0 == _count) { return; }
			const bgfx::Memory* memory = bgfx::alloc(_rows * _render.transformWidth * 16);
			memSet(memory->data, 0, memory->size);
			for (uint32_t ii = 0; ii < _count; ++ii)
			{ memCopy(memory->data + ii * 64, _render.items.getPtr(_first + ii)->model, 64); }
			bgfx::updateTexture2D(_render.transforms, 0, 0, 0, uint16_t(_row), _render.transformWidth, uint16_t(_rows), memory);
		};
		// Separate rows keep moving instances from uploading unchanged static transforms.
		if (_rebuild) { upload(0, _render.numStatic, 0, staticRows); }
		upload(_render.numStatic, dynamicCount, staticRows, dynamicRows);
	}
	struct MeshRenderSystem
	{
		static void startup(World& _world, ResMutT<MeshRenderResource> _render)
		{
			FROST_PROFILER_SCOPE("MeshRenderSystem::startup", 0xff66aadd);
			_render->items.setAllocator(_world.getAllocator()); _render->lods.setAllocator(_world.getAllocator());
			_render->bounds.setAllocator(_world.getAllocator()); _render->staticBounds.setAllocator(_world.getAllocator());
			FROST_ASSERT(0 != (bgfx::getCaps()->formats[bgfx::TextureFormat::RGBA32F] & BGFX_CAPS_FORMAT_TEXTURE_VERTEX),
				"Mesh transforms require vertex texture fetch support.");
			_render->transformWidth = uint16_t(min(1024u, uint32_t(bgfx::getCaps()->limits.maxTextureSize)) & ~3u);
			_render->transformSampler = bgfx::createUniform("s_meshTransforms", bgfx::UniformType::Sampler);
			_world.setComponentHook<MeshComponent>([](World& _world, Entity, EcsLifecycle::Enum _event, void*)
			{
				if (_event == EcsLifecycle::Insert || _event == EcsLifecycle::Remove || _event == EcsLifecycle::Despawn)
				{
					_world.getResourceMut<MeshRenderResource>()->rebuild = true;
					++_world.getResourceMut<LocalShadowResource>()->revision;
				}
			});
		}
		static void update(World& _world, ResT<RenderFrame> _frame, ResT<GraphicsSettings> _settings,
			QueryT<Entity, const MeshComponent&> _meshes, ResMutT<TransformResource> _transforms,
			ResMutT<MeshRenderResource> _render, ResMutT<GraphicsStatsResource> _stats, ResT<LocalShadowResource> _shadows,
			ResMutT<MeshDrawResource> _draws)
		{
			FROST_PROFILER_SCOPE("MeshRenderSystem::update", 0xff66aadd);

			MeshRenderResource& render = *_render;
			TransformResource& transforms = *_transforms;
			GraphicsStatsResource& stats = *_stats;
			const RenderFrame& frame = *_frame;
			const GraphicsSettings& settings = *_settings;
			const int64_t begin = getHPCounter();
			stats = GraphicsStatsResource{};
			render.visible.clear(); render.changes.clear();
			const bool rebuild = render.rebuild || render.revision != _shadows->revision || render.meshRevision != s_meshContext->revision;
			const auto prepare = [&](Entity _entity, const MeshComponent& _instance)
			{
				if (!isVisible(_world, _entity)) { return; }
				const MeshRef* mesh = getMeshRef(_instance.handle);
				float model[16];
				if (NULL == mesh || !worldTransform(model, _world, _entity, transforms)) { return; }
				for (float value : model) { if (!isFinite(value)) { return; } }
				const Aabb bounds = transformBounds(mesh->geometry->bounds, model);
				if (!isFinite(boundsArea(bounds))) { return; }
				if (render.count == render.items.getCapacity()) { render.items.setCapacity(max(128u, render.count * 2), render.count); }
				if (_entity.idx >= render.lods.getCapacity())
				{
					const uint32_t previous = render.lods.getCapacity();
					render.lods.setCapacity(max(_entity.idx + 1, max(128u, previous * 2)), previous);
					for (uint32_t ii = previous; ii < render.lods.getCapacity(); ++ii) { FROST_PLACEMENT_NEW(render.lods.getPtr(ii), MeshInstanceState)(); }
				}
				MeshInstanceState& state = *render.lods.getPtr(_entity.idx);
				if (state.generation != _entity.generation || state.mesh != _instance.handle.idx) { state.lod = 0; }
				state.generation = _entity.generation; state.mesh = _instance.handle.idx;
				MeshRenderItem& item = *render.items.getPtr(render.count);
				item = {};
				item.lod = min(state.lod, uint16_t(mesh->numLods - 1));
				item.entity = _entity; item.instance = _instance; item.mesh = mesh;
				memCopy(item.model, model, sizeof(model));
				item.bounds = bounds; item.radius = length(getExtents(bounds));
				item.batchOffset = render.batchOffsets[_instance.handle.idx];
				const Vec3 x = { model[0], model[1], model[2] }, y = { model[4], model[5], model[6] }, z = { model[8], model[9], model[10] };
				item.state = dot(cross(x, y), z) < 0.0f ? BGFX_STATE_FRONT_CCW : 0;
				state.renderIndex = render.count++;
				uint32_t& numBounds = _instance.isStatic ? render.numStaticBounds : render.numBounds;
				auto& storage = _instance.isStatic ? render.staticBounds : render.bounds;
				state.boundsOffset = numBounds;
				for (uint16_t level = 0; level < mesh->numLods; ++level) { numBounds += mesh->lods[level].numSections; }
				if (numBounds > storage.getCapacity()) { storage.setCapacity(max(numBounds, max(128u, storage.getCapacity() * 2)), state.boundsOffset); }
				if (_instance.isStatic)
				{
					uint32_t offset = state.boundsOffset;
					for (uint16_t level = 0; level < mesh->numLods; ++level)
					{
						const MeshLod& lod = mesh->lods[level];
						for (uint32_t ii = 0; ii < lod.numSections; ++ii) { *storage.getPtr(offset++) = transformBounds(lod.sections[ii].bounds, model); }
					}
				}
				const uint16_t shadowLod = settings.lods ? mesh->numLods - 1 : 0;
				meshBounds(render, item, shadowLod);
				render.inputs[_instance.isStatic ? 0 : 1].push_back({ bounds, _entity.idx, _instance.castShadows ? 3u : 1u });
				if (_instance.castShadows)
				{
					render.casterBounds = unionBounds(render.casterBounds, bounds);
					if (!_instance.isStatic) { ++render.dynamicCasters; }
				}
			};
			if (rebuild)
			{
				FROST_PROFILER_SCOPE("Prepare static meshes", 0xff66aadd);
				render.changes.push_back(render.staticCasterBounds);
				prepareMeshBatches(render);
				render.count = render.numBounds = render.numStaticBounds = 0;
				render.inputs[0].clear(); render.dynamic.clear();
				render.casterBounds = emptyBounds();
				_meshes.each([&](Entity _entity, const MeshComponent& _instance)
				{
					if (_instance.isStatic) { prepare(_entity, _instance); }
					else { render.dynamic.push_back(_entity); }
				});
				render.numStatic = render.count;
				render.staticCasterBounds = render.casterBounds;
				render.changes.push_back(render.staticCasterBounds);
				render.revision = _shadows->revision; render.meshRevision = s_meshContext->revision;
				render.rebuild = false;
			}
			if (rebuild || !render.dynamic.empty()) { ++render.sceneRevision; }
			render.count = render.numStatic; render.numBounds = render.dynamicCasters = 0;
			render.casterBounds = render.staticCasterBounds;
			render.inputs[1].clear();
			const uint32_t meshPool = EcsAccess::pool(_world, getEcsType<MeshComponent>());
			for (Entity entity : render.dynamic)
			{
				const auto* instance = static_cast<const MeshComponent*>(EcsAccess::component(_world, meshPool, entity));
				if (NULL != instance) { prepare(entity, *instance); }
			}
			uploadMeshTransforms(render, rebuild);
			for (uint8_t ii = 0; ii < 2; ++ii)
			{
				Bvh& tree = render.trees[ii];
				const uint32_t builds = tree.builds, refits = tree.refits;
				const int64_t buildTicks = tree.buildTicks, refitTicks = tree.refitTicks;
				if (0 != ii || rebuild) { updateBvh(tree, render.inputs[ii]); }
				stats.bvhBuildMs += double(tree.buildTicks - buildTicks) * 1000.0 / double(getHPFrequency());
				stats.bvhRefitMs += double(tree.refitTicks - refitTicks) * 1000.0 / double(getHPFrequency());
				stats.bvhBuilds += tree.builds - builds; stats.bvhRefits += tree.refits - refits;
				stats.bvhNodes += uint32_t(tree.nodes.size());
				stats.bvhBytes += uint64_t(tree.nodes.capacity()) * sizeof(BvhNode) + uint64_t(tree.primitives.capacity()) * sizeof(BvhPrimitive) +
					uint64_t(tree.slots.capacity() + tree.masks.capacity()) * sizeof(uint32_t);
				const auto visible = [&](const BvhPrimitive& _primitive)
				{
					const uint32_t index = render.lods.getPtr(_primitive.id)->renderIndex;
					if (!settings.frustumCulling || visibleBounds(render.items.getPtr(index)->bounds, frame.frustum))
					{ render.visible.push_back(index); }
					return false;
				};
				if (settings.bvhCulling && settings.frustumCulling)
				{ visitBvh(tree, [&](const Aabb& _bounds, uint32_t) { return visibleBounds(_bounds, frame.frustum); }, visible); }
				else { for (const BvhPrimitive& primitive : tree.primitives) { visible(primitive); } }
			}
			auto view = [&](uint32_t, uint32_t _begin, uint32_t _end)
			{
				for (uint32_t ii = _begin; ii < _end; ++ii)
				{
					MeshRenderItem& item = *render.items.getPtr(render.visible[ii]);
					item.visible = true;
					const Aabb bounds = transformBounds(item.bounds, frame.view);
					item.nearDepth = bounds.min.z; item.farDepth = bounds.max.z;
					if (!settings.lods) { item.lod = 0; }
					else
					{
						float pixels = item.radius * abs(frame.projection[5]) * float(frame.height);
						if (frame.cameraPosition[3] < 0.5f) { pixels /= max(0.001f, item.nearDepth); }
						const float threshold = max(1.0f, settings.lodPixels);
						while (item.lod + 1 < item.mesh->numLods && pixels < threshold * ldexp(0.85f, -int(item.lod))) { ++item.lod; }
						while (item.lod > 0 && pixels > threshold * ldexp(1.15f, 1 - int(item.lod))) { --item.lod; }
					}
					meshBounds(render, item, item.lod);
					render.lods.getPtr(item.entity.idx)->lod = item.lod;
				}
			};
			if (render.visible.size() >= 1024) { _draws->workers->run(uint32_t(render.visible.size()), view); }
			else { view(0, 0, uint32_t(render.visible.size())); }
			stats.meshes = render.count; stats.visibleMeshes = uint32_t(render.visible.size());
			stats.sharedGeometries = s_meshContext->numGeometries; stats.meshBvhBytes = s_meshContext->bvhBytes;
			stats.spatialUpdateMs = double(getHPCounter() - begin) * 1000.0 / double(getHPFrequency());
		}
		static void shutdown(ResMutT<MeshRenderResource> _render)
		{
			if (bgfx::isValid(_render->transforms)) { bgfx::destroy(_render->transforms); }
			bgfx::destroy(_render->transformSampler);
		}
	};

	struct MeshDrawSystem
	{
		static void startup(World& _world, ResMutT<MeshDrawResource> _draws, ResT<GraphicsDesc> _desc)
		{
			FROST_PROFILER_SCOPE("MeshDrawSystem::startup", 0xff66aadd);
			_draws->draws.setAllocator(_world.getAllocator());
			_draws->workers = FROST_NEW(_world.getAllocator(), MeshWorkers)();
			_draws->workers->startup(_desc->workerThreads);
			bgfx::setPaletteColor(0, UINT32_C(0x00000000));
			struct Vertex { float x, y, z, u, v; };
			Vertex vertices[] = { { -1, 1, 0, 0, 0 }, { 3, 1, 0, 2, 0 }, { -1, -3, 0, 0, 2 } };
			if (bgfx::getCaps()->originBottomLeft) { for (Vertex& vertex : vertices) { vertex.v = 1.0f - vertex.v; } }
			bgfx::VertexLayout layout;
			layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
				.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).end();
			_draws->fullscreen = bgfx::createVertexBuffer(bgfx::copy(vertices, sizeof(vertices)), layout);
		}
		static void shutdown(World& _world, ResMutT<MeshDrawResource> _draws)
		{
			_draws->workers->shutdown();
			deleteObject(_world.getAllocator(), _draws->workers); _draws->workers = NULL;
			_world.setComponentHook<MeshComponent>(NULL);
			bgfx::destroy(_draws->fullscreen);
		}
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
		bool depthOnly = false, indexed = true, materials = true;
		ShadowCasters casters = ShadowCasters::All;
		void (*bind)(const void*, uint8_t) = NULL;
		const void* data = NULL;
	};

	static void gatherMeshes(const MeshRenderResource& _render, MeshDrawResource& _draws, const MeshPass& _pass,
		const MeshView* _views, uint8_t _numViews, const GraphicsSettings& _settings, MeshPassStats& _stats)
	{
		FROST_PROFILER_SCOPE("gatherMeshes", 0xff66aadd);
		_draws.render = &_render;
		for (auto& list : _draws.lists) { list.draws.clear(); list.stats = {}; }
		uint8_t active = 0;
		for (uint8_t ii = 0; ii < _numViews; ++ii) { if (_views[ii].enabled) { active |= uint8_t(1 << ii); } }
		struct Entry { uint32_t node; uint8_t active, inside, tree; };
		Entry roots[16];
		uint32_t numRoots = 0;
		const bool camera = !_pass.depthOnly && _settings.frustumCulling;
		const bool bvh = !camera && _settings.bvhCulling && _settings.frustumCulling;
		if (bvh && 0 != active)
		{
			for (uint8_t ii = 0; ii < 2; ++ii)
			{
				if ((_pass.casters == ShadowCasters::Static && ii == 1) || (_pass.casters == ShadowCasters::Dynamic && ii == 0)) { continue; }
				if (!_render.trees[ii].nodes.empty()) { roots[numRoots++] = { 0, active, 0, ii }; }
			}
			// Independent subtrees share immutable scene data and write separate draw lists.
			for (uint8_t depth = 0; depth < 3; ++depth)
			{
				const uint32_t count = numRoots;
				for (uint32_t ii = 0; ii < count; ++ii)
				{
					const BvhNode& node = _render.trees[roots[ii].tree].nodes[roots[ii].node];
					if (0 == node.count)
					{
						roots[numRoots] = roots[ii]; roots[numRoots++].node = node.first + 1;
						roots[ii].node = node.first;
					}
				}
			}
		}
		auto work = [&](uint32_t _worker, uint32_t _begin, uint32_t _end)
		{
			auto& list = _draws.lists[_worker];
			MeshPassStats& stats = list.stats;
			const auto gather = [&](uint32_t _index, uint8_t _viewsMask, uint8_t _insideMask)
			{
				const MeshRenderItem& item = *_render.items.getPtr(_index);
				if (_pass.depthOnly && (!item.instance.castShadows ||
					(_pass.casters == ShadowCasters::Static && !item.instance.isStatic) ||
					(_pass.casters == ShadowCasters::Dynamic && item.instance.isStatic))) { return; }
				++stats.meshesTested;
				const uint16_t lodIndex = _pass.depthOnly ? (_settings.lods ? item.mesh->numLods - 1 : 0) : item.lod;
				const MeshLod& lod = item.mesh->lods[lodIndex];
				const uint32_t boundsOffset = _render.lods.getPtr(item.entity.idx)->boundsOffset + lod.boundsOffset;
				uint8_t visibleViews = 0;
				for (uint8_t ii = 0; ii < _numViews; ++ii)
				{
					if (0 == (_viewsMask & (1 << ii))) { continue; }
					const MeshView& view = _views[ii];
					if (_settings.frustumCulling && 0 == (_insideMask & (1 << ii)) &&
						((NULL != view.frustum && !visibleBounds(item.bounds, view.frustum)) ||
						 (NULL != view.bounds && !overlap(item.bounds, *view.bounds))))
					{ stats.culled += lod.numSections; continue; }
					visibleViews |= uint8_t(1 << ii);
				}
				if (0 == visibleViews) { return; }
				++stats.candidates;
				for (uint32_t group = 0; group < lod.numSections; ++group)
				{
					const Aabb& bounds = *(item.instance.isStatic ? _render.staticBounds : _render.bounds).getPtr(boundsOffset + group);
					const uint32_t batch = _render.batchIds[item.batchOffset + (lod.boundsOffset + group) * 4 +
						(_pass.depthOnly ? 2 : 0) + (item.state ? 1 : 0)];
					for (uint8_t ii = 0; ii < _numViews; ++ii)
					{
						if (0 == (visibleViews & (1 << ii))) { continue; }
						const MeshView& view = _views[ii];
						if (_settings.frustumCulling && 0 == (_insideMask & (1 << ii)) &&
							((NULL != view.frustum && !visibleBounds(bounds, view.frustum)) ||
							 (NULL != view.bounds && !overlap(bounds, *view.bounds))))
						{ ++stats.culled; continue; }
						list.draws.push_back({ _index, (batch << 3) | ii });
					}
				}
			};
			if (!bvh)
			{
				for (uint32_t ii = _begin; ii < _end; ++ii) { gather(camera ? _render.visible[ii] : ii, active, 0); }
				return;
			}
			for (uint32_t root = _begin; root < _end; ++root)
			{
				const Bvh& tree = _render.trees[roots[root].tree];
				Entry stack[64] = { roots[root] };
				uint32_t count = 1;
				while (0 != count)
				{
					Entry entry = stack[--count];
					const BvhNode& node = tree.nodes[entry.node];
					if (_pass.depthOnly && 0 == (tree.masks[entry.node] & 2)) { continue; }
					++stats.nodesTested;
					for (uint8_t ii = 0; ii < _numViews; ++ii)
					{
						const uint8_t bit = uint8_t(1 << ii);
						if (0 == (entry.active & bit) || 0 != (entry.inside & bit)) { continue; }
						const MeshView& view = _views[ii];
						const uint8_t classification = NULL == view.frustum ? 2 : classifyBounds(node.bounds, view.frustum);
						if (0 == classification || (NULL != view.bounds && !overlap(node.bounds, *view.bounds)))
						{ entry.active &= ~bit; continue; }
						if (2 == classification && NULL == view.bounds) { entry.inside |= bit; }
					}
					if (0 == entry.active) { continue; }
					if (0 == node.count)
					{
						stack[count++] = { node.first + 1, entry.active, entry.inside, entry.tree };
						stack[count++] = { node.first, entry.active, entry.inside, entry.tree };
						continue;
					}
					for (uint32_t ii = node.first; ii < node.first + node.count; ++ii)
					{ gather(_render.lods.getPtr(tree.primitives[ii].id)->renderIndex, entry.active, entry.inside); }
				}
			}
		};
		const uint32_t count = bvh ? numRoots : (camera ? uint32_t(_render.visible.size()) : _render.count);
		if (_render.count >= 4096) { _draws.workers->run(count, work); }
		else { work(0, 0, count); }
		_draws.count = 0;
		_draws.batches.assign(_render.batches.size() * 8, {});
		_draws.active.clear();
		for (const auto& list : _draws.lists)
		{
			for (const MeshDraw& draw : list.draws)
			{
				auto& batch = _draws.batches[draw.key];
				if (0 == batch.count++) { _draws.active.push_back(draw.key); }
			}
			_stats.nodesTested += list.stats.nodesTested; _stats.meshesTested += list.stats.meshesTested;
			_stats.candidates += list.stats.candidates; _stats.culled += list.stats.culled;
		}
		for (uint32_t key : _draws.active)
		{
			auto& batch = _draws.batches[key];
			batch.offset = _draws.count; _draws.count += batch.count;
		}
		if (_draws.count > _draws.draws.getCapacity())
		{ _draws.draws.setCapacity(max(_draws.count, _draws.draws.getCapacity() * 2), 0); }
		// Group instances directly by cached batch. bgfx sorts the resulting draw calls.
		for (const auto& list : _draws.lists)
		{
			for (const MeshDraw& draw : list.draws)
			{ *_draws.draws.getPtr(_draws.batches[draw.key].offset++) = draw; }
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

	static void submitMeshes(MeshDrawResource& _draws, const MaterialUniforms& _uniforms,
		const MeshPass& _pass, const GraphicsSettings& _settings, MeshPassStats& _stats)
	{
		FROST_PROFILER_SCOPE("submitMeshes", 0xff66aadd);

		const MeshRenderResource& render = *_draws.render;
		const uint32_t perRow = render.transformWidth / 4;
		const uint32_t staticSlots = (render.numStatic + perRow - 1) / perRow * perRow;
		FROST_PROFILER_SCOPE("Encode draw batches", 0xff99aadd);
		for (uint32_t key : _draws.active)
		{
			const auto& range = _draws.batches[key];
			uint32_t begin = range.offset - range.count;
			const uint32_t end = range.offset;
			const MeshBatch& batch = render.batches[key >> 3];
			const uint8_t view = uint8_t(key & 7);
			const uint8_t variant = _pass.depthOnly && NULL != batch.material ? 1 : 0;
			while (begin < end)
			{
				uint32_t count = 1;
				bgfx::InstanceDataBuffer instances;
				if (_settings.instancing && bgfx::isValid(_pass.instancedPrograms[variant]))
				{
					// Fullscreen draws use a persistent vertex buffer, so no transient reservation is needed.
					count = max(1u, bgfx::getAvailInstanceDataBuffer(end - begin, 16));
				}
				if (count > 1)
				{
					bgfx::allocInstanceDataBuffer(&instances, count, 16);
					for (uint32_t ii = 0; ii < count; ++ii)
					{
						const uint32_t item = _draws.draws.getPtr(begin + ii)->item;
						const uint32_t index = item < render.numStatic ? item : staticSlots + item - render.numStatic;
						const float address[] = { float(index % perRow * 4), float(index / perRow), 0, 0 };
						memCopy(instances.data + ii * 16, address, sizeof(address));
					}
				}
				if (NULL != _pass.bind) { _pass.bind(_pass.data, view); }
				if (_pass.materials && NULL != batch.material) { bindMaterial(*batch.material, _uniforms, _pass.depthOnly); }
				bgfx::setVertexBuffer(0, batch.group->vertexBuffer);
				if (_pass.indexed) { bgfx::setIndexBuffer(batch.group->indexBuffer, 0, batch.group->numIndices); }
				bgfx::ProgramHandle program = _pass.programs[variant];
				if (count > 1)
				{
					bgfx::setTexture(5, render.transformSampler, render.transforms);
					bgfx::setInstanceDataBuffer(&instances); program = _pass.instancedPrograms[variant];
				}
				else { bgfx::setTransform(render.items.getPtr(_draws.draws.getPtr(begin)->item)->model); }
				bgfx::setState(batch.state | _pass.state);
				bgfx::submit(_pass.view, program);
				++_stats.draws;
				_stats.instances += count;
				_stats.views[view] += count;
				_stats.triangles += uint64_t(count) * batch.group->numIndices / 3;
				_stats.vertices += uint64_t(count) * batch.group->numVertices;
				if (NULL != batch.material && batch.material->masked) { ++_stats.masked; }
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
	struct LightingBuffer
	{
		enum Enum { DirectDiffuse, DirectSpecular, SkyDiffuse, IndirectDiffuse, Count };
	};
	struct SceneTargets
	{
		bgfx::TextureHandle textures[GBuffer::Count] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::TextureHandle color = BGFX_INVALID_HANDLE;
		bgfx::TextureHandle light[LightingBuffer::Count] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		bgfx::FrameBufferHandle direct = BGFX_INVALID_HANDLE, indirect = BGFX_INVALID_HANDLE;
		bgfx::FrameBufferHandle geometry = BGFX_INVALID_HANDLE, lighting = BGFX_INVALID_HANDLE;
		bgfx::FrameBufferHandle debug = BGFX_INVALID_HANDLE;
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
