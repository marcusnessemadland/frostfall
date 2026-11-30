/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_GRAPHICS_RAY_SCENE_H
#define FROST_GRAPHICS_RAY_SCENE_H

#include "graphics_p.h"

namespace frost
{
	static int32_t alphaAddress(
		int32_t _value, uint32_t _size, uint32_t _sampler, uint32_t _clamp, uint32_t _mirror)
	{
		const int32_t size = int32_t(_size);
		if (0 != (_sampler & _clamp)) { return clamp(_value, 0, size - 1); }
		const int32_t period = 0 != (_sampler & _mirror) ? size * 2 : size;
		const int32_t value = (_value % period + period) % period;
		return value < size ? value : period - value - 1;
	}
	static float alphaCoordinate(float _value, uint32_t _sampler, uint32_t _clamp, uint32_t _mirror)
	{
		if (0 != (_sampler & _clamp)) { return clamp(_value, 0.0f, 1.0f); }
		const float period = 0 != (_sampler & _mirror) ? 2.0f : 1.0f;
		const float value = (_value / period - floor(_value / period)) * period;
		return value > 1.0f ? 2.0f - value : value;
	}
	static float textureAlpha(const TextureRef& _texture, float _u, float _v, uint32_t _sampler)
	{
		if (_texture.alpha.empty()) { return 1.0f; }
		const auto sample = [&](int32_t _x, int32_t _y)
		{
			const uint32_t x = uint32_t(alphaAddress(
				_x, _texture.width, _sampler, TextureSampler::ClampU, TextureSampler::MirrorU));
			const uint32_t y = uint32_t(alphaAddress(
				_y, _texture.height, _sampler, TextureSampler::ClampV, TextureSampler::MirrorV));
			const uint32_t index = y * _texture.width + x;
			return float((_texture.alpha[index / 4] >> ((index % 4) * 8)) & 255) / 255.0f;
		};
		const float x =
			alphaCoordinate(_u, _sampler, TextureSampler::ClampU, TextureSampler::MirrorU) *
			float(_texture.width);
		const float y =
			alphaCoordinate(_v, _sampler, TextureSampler::ClampV, TextureSampler::MirrorV) *
			float(_texture.height);
		if (0 != (_sampler & TextureSampler::Point))
		{
			return sample(int32_t(floor(x)), int32_t(floor(y)));
		}
		const float left = floor(x - 0.5f), top = floor(y - 0.5f), u = x - 0.5f - left,
					v = y - 0.5f - top;
		return lerp(
			lerp(sample(int32_t(left), int32_t(top)), sample(int32_t(left) + 1, int32_t(top)), u),
			lerp(sample(int32_t(left), int32_t(top) + 1),
				sample(int32_t(left) + 1, int32_t(top) + 1), u),
			v);
	}
	static bool raycastMesh(const MeshRenderItem& _item, const GraphicsRay& _ray, GraphicsHit& _hit)
	{
		float inverse[16];
		mtxInverse(inverse, _item.model);
		const Vec3 origin = mul(_ray.origin, inverse);
		const Vec3 direction = mulXyz0(_ray.direction, inverse);
		const MeshBvh& mesh = _item.mesh->geometry->rays;
		bool found = false;
		visitBvh(
			mesh.tree, [&](const Aabb& _bounds, uint32_t)
			{ return intersectBounds(origin, direction, _bounds, _ray.tMin, _hit.distance); },
			[&](const BvhPrimitive& _primitive)
			{
				const RayTriangle& triangle = mesh.triangles[_primitive.id];
				const RayVertex &a = mesh.vertices[triangle.vertices[0]],
								&b = mesh.vertices[triangle.vertices[1]],
								&c = mesh.vertices[triangle.vertices[2]];
				const MeshSection& section = _item.mesh->lods[0].sections[triangle.section];
				const MeshMaterialBinding& binding = _item.mesh->materials[section.materialSlot];
				const MaterialRef& material = *binding.material;
				float distance, u, v;
				if (!intersectTriangle(origin, direction, a.position, b.position, c.position,
						_ray.tMin, _hit.distance,
						_ray.cullBackFaces &&
							0 == (material.desc.flags & MaterialFlags::DoubleSided),
						distance, u, v))
				{
					return false;
				}
				const float w = 1.0f - u - v, texU = a.u * w + b.u * u + c.u * v,
							texV = a.v * w + b.v * u + c.v * v;
				if (material.masked)
				{
					const TextureRef* texture =
						getTextureRef(material.desc.textures[MaterialTexture::BaseColor]);
					const float alpha = material.desc.baseColor[3] *
						(NULL == texture
								? 1.0f
								: textureAlpha(*texture, texU, texV, material.desc.samplers[0]));
					if (alpha < material.desc.alphaCutoff) { return false; }
				}
				const Vec3 normal = add(add(mul(a.normal, w), mul(b.normal, u)), mul(c.normal, v));
				Vec3 worldNormal = { inverse[0] * normal.x + inverse[1] * normal.y +
						inverse[2] * normal.z,
					inverse[4] * normal.x + inverse[5] * normal.y + inverse[6] * normal.z,
					inverse[8] * normal.x + inverse[9] * normal.y + inverse[10] * normal.z };
				if (dot(worldNormal, worldNormal) > 0.0f) { worldNormal = normalize(worldNormal); }
				_hit.entity = _item.entity;
				_hit.material = binding.handle;
				_hit.triangle = _primitive.id;
				_hit.section = triangle.section;
				_hit.distance = distance;
				_hit.u = u;
				_hit.v = v;
				_hit.normal = worldNormal;
				_hit.texcoord[0] = texU;
				_hit.texcoord[1] = texV;
				found = true;
				return _ray.anyHit;
			});
		return found;
	}
	bool raycast(const World& _world, const GraphicsRay& _ray, GraphicsHit& _hit)
	{
		_hit = {};
		_hit.distance = _ray.tMax;
		if (!isFinite(_ray.origin.x) || !isFinite(_ray.origin.y) || !isFinite(_ray.origin.z) ||
			!isFinite(_ray.direction.x) || !isFinite(_ray.direction.y) ||
			!isFinite(_ray.direction.z) || !isFinite(_ray.tMin) || !isFinite(_ray.tMax) ||
			_ray.tMin < 0.0f || _ray.tMax < _ray.tMin ||
			dot(_ray.direction, _ray.direction) == 0.0f)
		{
			return false;
		}
		const MeshRenderResource* render = _world.getResource<MeshRenderResource>();
		if (NULL == render) { return false; }
		bool found = false;
		for (const Bvh& tree : render->trees)
		{
			visitBvh(
				tree,
				[&](const Aabb& _bounds, uint32_t _mask)
				{
					return 0 != (_ray.mask & _mask) &&
						intersectBounds(
							_ray.origin, _ray.direction, _bounds, _ray.tMin, _hit.distance);
				},
				[&](const BvhPrimitive& _primitive)
				{
					if (0 == (_ray.mask & _primitive.mask)) { return false; }
					const MeshRenderItem& item =
						*render->items.getPtr(render->lods.getPtr(_primitive.id)->renderIndex);
					if (raycastMesh(item, _ray, _hit))
					{
						found = true;
						return _ray.anyHit;
					}
					return false;
				});
			if (found && _ray.anyHit) { break; }
		}
		return found;
	}

	// Compute ABI: word offsets throughout. Nodes are 8 words, vertices 8, triangles 4.
	struct RaySceneResource
	{
		std::vector<uint32_t> words, uploaded, instances;
		bgfx::DynamicIndexBufferHandle buffer = BGFX_INVALID_HANDLE;
		bgfx::ProgramHandle query = BGFX_INVALID_HANDLE, debug = BGFX_INVALID_HANDLE;
		bgfx::ProgramHandle boundsProgram = BGFX_INVALID_HANDLE;
		bgfx::VertexBufferHandle boundsVertices = BGFX_INVALID_HANDLE;
		bgfx::IndexBufferHandle boundsIndices = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle boundsParameters = BGFX_INVALID_HANDLE;
		std::vector<float> bounds;
		bgfx::UniformHandle parameters = BGFX_INVALID_HANDLE,
							inverseViewProjection = BGFX_INVALID_HANDLE;
		bgfx::TextureHandle output = BGFX_INVALID_HANDLE;
		uint32_t prefix = 0, meshRevision = UINT32_MAX, sceneRevision = UINT32_MAX, capacity = 0;
		uint16_t width = 0, height = 0;
		bool ready = false;
	};
	static uint32_t appendRayData(std::vector<uint32_t>& _words, const void* _data, size_t _size)
	{
		const uint32_t offset = uint32_t(_words.size());
		_words.resize(offset + (_size + 3) / 4, 0);
		if (0 != _size) { memCopy(_words.data() + offset, _data, _size); }
		return offset;
	}
	static void packRayAssets(RaySceneResource& _scene)
	{
		_scene.words.assign(8, UINT32_MAX);
		for (uint16_t ii = 0; ii < s_textureContext->handles->getNumHandles(); ++ii)
		{
			TextureRef& texture =
				s_textureContext->refs[s_textureContext->handles->getHandleAt(ii)];
			texture.rayOffset = texture.alpha.empty()
				? UINT32_MAX
				: appendRayData(
					  _scene.words, texture.alpha.data(), texture.alpha.size() * sizeof(uint32_t));
			texture.rayColorOffset = texture.rayTexels.empty() ? UINT32_MAX
				: appendRayData(_scene.words, texture.rayTexels.data(),
					texture.rayTexels.size() * sizeof(uint32_t));
		}
		for (MeshGeometry* head : s_meshContext->geometries)
		{
			for (MeshGeometry* geometry = head; NULL != geometry; geometry = geometry->next)
			{
				const MeshBvh& mesh = geometry->rays;
				const uint32_t nodes = appendRayData(
					_scene.words, mesh.tree.nodes.data(), mesh.tree.nodes.size() * sizeof(BvhNode));
				const uint32_t primitives = uint32_t(_scene.words.size());
				for (const BvhPrimitive& primitive : mesh.tree.primitives)
				{
					_scene.words.push_back(primitive.id);
				}
				const uint32_t triangles = appendRayData(_scene.words, mesh.triangles.data(),
					mesh.triangles.size() * sizeof(RayTriangle));
				const uint32_t vertices = appendRayData(
					_scene.words, mesh.vertices.data(), mesh.vertices.size() * sizeof(RayVertex));
				const uint32_t sections = uint32_t(_scene.words.size());
				for (uint32_t ii = 0; ii < geometry->lods[0].numSections; ++ii)
				{
					_scene.words.push_back(geometry->lods[0].sections[ii].materialSlot);
				}
				const uint32_t descriptor[] = { nodes, primitives, triangles, vertices, sections };
				geometry->rayOffset = appendRayData(_scene.words, descriptor, sizeof(descriptor));
			}
		}
		for (uint16_t ii = 0; ii < s_meshContext->handles->getNumHandles(); ++ii)
		{
			MeshRef& mesh = s_meshContext->refs[s_meshContext->handles->getHandleAt(ii)];
			mesh.rayOffset = uint32_t(_scene.words.size());
			for (uint16_t slot = 0; slot < mesh.numMaterials; ++slot)
			{
				const MaterialRef& material = *mesh.materials[slot].material;
				const TextureRef* texture = getTextureRef(material.desc.textures[0]);
				const float alpha[] = { material.desc.baseColor[3], material.desc.alphaCutoff };
				appendRayData(_scene.words, alpha, sizeof(alpha));
				_scene.words.push_back((material.masked ? 1u : 0u) |
					(material.desc.flags & MaterialFlags::DoubleSided));
				_scene.words.push_back(NULL == texture ? UINT32_MAX : texture->rayOffset);
				_scene.words.push_back(NULL == texture ? 1 : texture->width);
				_scene.words.push_back(NULL == texture ? 1 : texture->height);
				_scene.words.push_back(material.desc.samplers[0]);
				_scene.words.push_back(mesh.materials[slot].handle.idx);
			}
		}
		// A handle-indexed material table is shared by all software ray consumers.
		std::vector<uint32_t> materials(s_materialContext->handles->getMaxHandles(), UINT32_MAX);
		const auto materialData = [&](const MaterialRef& _material)
		{
			const MaterialCreate& desc = _material.desc;
			const uint32_t offset = appendRayData(_scene.words, desc.baseColor, 16);
			const float emission[] = { desc.emissive.x * desc.emissiveStrength,
				desc.emissive.y * desc.emissiveStrength,
				desc.emissive.z * desc.emissiveStrength, desc.metallic };
			appendRayData(_scene.words, emission, sizeof(emission));
			const float parameters[] = { desc.roughness, desc.normalScale,
				desc.occlusionStrength, 0 };
			appendRayData(_scene.words, parameters, sizeof(parameters));
			for (uint8_t map = 0; map < MaterialTexture::Count; ++map)
			{
				const TextureRef* texture = getTextureRef(desc.textures[map]);
				const uint32_t image[] = {
					NULL == texture ? UINT32_MAX : texture->rayColorOffset,
					NULL == texture ? 1u : texture->rayWidth,
					NULL == texture ? 1u : texture->rayHeight,
					(NULL == texture ? 0u : uint32_t(texture->rayMips) |
						(uint32_t(texture->srgb) << 8)) | (desc.samplers[map] << 16) };
				appendRayData(_scene.words, image, sizeof(image));
			}
			return offset;
		};
		const MaterialRef fallback;
		_scene.words[7] = materialData(fallback);
		for (uint16_t ii = 0; ii < s_materialContext->handles->getNumHandles(); ++ii)
		{
			const uint16_t index = s_materialContext->handles->getHandleAt(ii);
			materials[index] = materialData(s_materialContext->refs[index]);
		}
		_scene.words[6] = appendRayData(
			_scene.words, materials.data(), materials.size() * sizeof(uint32_t));
		_scene.prefix = uint32_t(_scene.words.size());
		_scene.meshRevision = s_meshContext->revision;
	}
	static void uploadRayScene(
		RaySceneResource& _scene, const MeshRenderResource& _render, GraphicsStatsResource& _stats)
	{
		const bool assetsChanged = _scene.meshRevision != s_meshContext->revision;
		if (bgfx::isValid(_scene.buffer) && !assetsChanged && _scene.sceneRevision == _render.sceneRevision)
		{
			_stats.raySceneBytes = uint64_t(_scene.capacity) * sizeof(uint32_t);
			_scene.ready = true;
			return;
		}
		if (assetsChanged) { packRayAssets(_scene); _scene.uploaded.clear(); }
		_scene.words.resize(_scene.prefix);
		for (uint8_t ii = 0; ii < 2; ++ii)
		{
			const Bvh& tree = _render.trees[ii];
			const uint32_t nodes = tree.nodes.empty()
				? UINT32_MAX
				: appendRayData(
					  _scene.words, tree.nodes.data(), tree.nodes.size() * sizeof(BvhNode));
			const uint32_t primitives = uint32_t(_scene.words.size());
			for (const BvhPrimitive& primitive : tree.primitives)
			{
				_scene.words.push_back(primitive.id);
			}
			_scene.words[ii * 2] = nodes;
			_scene.words[ii * 2 + 1] = primitives;
		}
		_scene.instances.assign(_render.lods.getCapacity(), UINT32_MAX);
		for (uint32_t ii = 0; ii < _render.count; ++ii)
		{
			const MeshRenderItem& item = *_render.items.getPtr(ii);
			float inverse[16];
			mtxInverse(inverse, item.model);
			_scene.instances[item.entity.idx] =
				appendRayData(_scene.words, inverse, sizeof(inverse));
			const uint32_t descriptor[] = { item.entity.idx, item.entity.generation,
				item.mesh->geometry->rayOffset, item.mesh->rayOffset,
				item.instance.castShadows ? 3u : 1u, 0, 0, 0 };
			appendRayData(_scene.words, descriptor, sizeof(descriptor));
		}
		const uint32_t instances = appendRayData(
			_scene.words, _scene.instances.data(), _scene.instances.size() * sizeof(uint32_t));
		_scene.words[4] = instances;
		_scene.words[5] = uint32_t(_scene.instances.size());
		const uint32_t size = uint32_t(_scene.words.size());
		const bool resized = size > _scene.capacity;
		if (resized)
		{
			if (bgfx::isValid(_scene.buffer)) { bgfx::destroy(_scene.buffer); }
			_scene.capacity = max(size, max(256u, _scene.capacity * 2));
			_scene.buffer = bgfx::createDynamicIndexBuffer(
				_scene.capacity, BGFX_BUFFER_INDEX32 | BGFX_BUFFER_COMPUTE_READ);
			_scene.uploaded.clear();
		}
		if (!bgfx::isValid(_scene.buffer))
		{
			_scene.capacity = 0;
			return;
		}
		// Only the header and scene suffix need comparison; immutable geometry is never scanned per
		// frame.
		const auto upload = [&](uint32_t _first, uint32_t _last, uint32_t _previous)
		{
			uint32_t first = _first, previous = _previous;
			while (first < _last && previous < _scene.uploaded.size() &&
				_scene.words[first] == _scene.uploaded[previous])
			{
				++first;
				++previous;
			}
			if (uint64_t(_previous) + _last - _first <= _scene.uploaded.size())
			{
				while (_last > first &&
					_scene.words[_last - 1] == _scene.uploaded[_previous + _last - _first - 1])
				{
					--_last;
				}
			}
			if (first < _last)
			{
				bgfx::update(_scene.buffer, first,
					bgfx::copy(_scene.words.data() + first, (_last - first) * sizeof(uint32_t)));
				_stats.rayUploadBytes += uint64_t(_last - first) * sizeof(uint32_t);
			}
		};
		upload(0, 8, 0);
		if ((assetsChanged || resized) && _scene.prefix > 8)
		{
			bgfx::update(_scene.buffer, 8,
				bgfx::copy(_scene.words.data() + 8, (_scene.prefix - 8) * sizeof(uint32_t)));
			_stats.rayUploadBytes += uint64_t(_scene.prefix - 8) * sizeof(uint32_t);
		}
		upload(_scene.prefix, size, 8);
		_scene.uploaded.resize(8 + size - _scene.prefix);
		memCopy(_scene.uploaded.data(), _scene.words.data(), 8 * sizeof(uint32_t));
		memCopy(_scene.uploaded.data() + 8, _scene.words.data() + _scene.prefix,
			(size - _scene.prefix) * sizeof(uint32_t));
		_stats.raySceneBytes = uint64_t(_scene.capacity) * sizeof(uint32_t);
		_scene.ready = bgfx::isValid(_scene.buffer);
		_scene.sceneRevision = _render.sceneRevision;
	}

	// Rays: origin/tMin, direction/tMax, mask/flags/padding (12 words).
	// Hits: entity/generation/triangle/section, t/u/v/material, normal/padding, UV/padding (16
	// words).
	static void dispatchRays(const RaySceneResource& _scene, bgfx::IndexBufferHandle _rays,
		bgfx::IndexBufferHandle _hits, uint32_t _count, bgfx::ViewId _view)
	{
		if (!_scene.ready || 0 == _count) { return; }
		const uint32_t groups = _count / 64 + (0 != _count % 64), width = min(groups, 65535u);
		const float parameters[] = { float(_count & 65535), float(_count >> 16), float(width * 64),
			0 };
		bgfx::setUniform(_scene.parameters, parameters);
		bgfx::setBuffer(0, _scene.buffer, bgfx::Access::Read);
		bgfx::setBuffer(1, _rays, bgfx::Access::Read);
		bgfx::setBuffer(2, _hits, bgfx::Access::Write);
		bgfx::dispatch(_view, _scene.query, width, (groups + width - 1) / width);
	}
	struct RaySceneSystem
	{
		static void startup(ResMutT<RaySceneResource> _scene)
		{
			if (0 == (bgfx::getCaps()->supported & BGFX_CAPS_COMPUTE) ||
				bgfx::getCaps()->limits.maxComputeBindings < 3)
			{
				return;
			}
			const auto type = bgfx::getRendererType();
			_scene->query = bgfx::createProgram(
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "cs_ray_query"), true);
			_scene->debug = bgfx::createProgram(
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "cs_ray_debug"), true);
			_scene->parameters = bgfx::createUniform("u_rayParameters", bgfx::UniformType::Vec4);
			_scene->inverseViewProjection =
				bgfx::createUniform("u_rayInverseViewProjection", bgfx::UniformType::Mat4);
			bgfx::setViewName(kRenderPassRay, "Ray Queries");
			bgfx::setViewName(kRenderPassBvh, "BVH Bounds");
			_scene->boundsProgram = createProgram("vs_bvh_debug", "fs_bvh_debug");
			_scene->boundsParameters = bgfx::createUniform("u_bvhDebug", bgfx::UniformType::Vec4);
			float vertices[8][3];
			for (uint8_t corner = 0; corner < 8; ++corner)
			{
				vertices[corner][0] = float(corner & 1);
				vertices[corner][1] = float((corner >> 1) & 1);
				vertices[corner][2] = float((corner >> 2) & 1);
			}
			const uint16_t indices[] = { 0,1, 2,3, 4,5, 6,7, 0,2, 1,3, 4,6, 5,7, 0,4, 1,5, 2,6, 3,7 };
			bgfx::VertexLayout layout;
			layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).end();
			_scene->boundsVertices = bgfx::createVertexBuffer(bgfx::copy(vertices, sizeof(vertices)), layout);
			_scene->boundsIndices = bgfx::createIndexBuffer(bgfx::copy(indices, sizeof(indices)));
			bgfx::setName(_scene->boundsVertices, "BVH bounds corners");
			bgfx::setName(_scene->boundsIndices, "BVH bounds edges");
		}
		static void update(ResT<RenderFrame> _frame, ResT<GraphicsSettings> _settings,
			ResT<MeshRenderResource> _render, ResMutT<RaySceneResource> _scene,
			ResMutT<GraphicsStatsResource> _stats)
		{
			FROST_PROFILER_SCOPE("RaySceneSystem::update", 0xff66aadd);
			_scene->ready = false;
			if ((!_settings->diffuseGi && !_settings->rayQueries && !_settings->rayDebug) ||
				!bgfx::isValid(_scene->query))
			{
				return;
			}
			uploadRayScene(*_scene, *_render, *_stats);
			if (!_scene->ready || !_settings->rayDebug || 0 == _frame->width || 0 == _frame->height)
			{
				return;
			}
			if (_scene->width != _frame->width || _scene->height != _frame->height)
			{
				if (bgfx::isValid(_scene->output)) { bgfx::destroy(_scene->output); }
				_scene->width = _frame->width;
				_scene->height = _frame->height;
				_scene->output = bgfx::createTexture2D(_scene->width, _scene->height, false, 1,
					bgfx::TextureFormat::RGBA8,
					BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			}
			const float parameters[] = { float(_frame->width), float(_frame->height),
				bgfx::getCaps()->homogeneousDepth ? -1.0f : 0.0f,
				bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f };
			bgfx::setUniform(_scene->parameters, parameters);
			bgfx::setUniform(_scene->inverseViewProjection, _frame->inverseViewProjection);
			bgfx::setBuffer(0, _scene->buffer, bgfx::Access::Read);
			bgfx::setImage(1, _scene->output, 0, bgfx::Access::Write);
			bgfx::dispatch(
				kRenderPassRay, _scene->debug, (_frame->width + 7) / 8, (_frame->height + 7) / 8);
		}
		static void draw(World& _world, ResT<RenderFrame> _frame, ResT<GraphicsSettings> _settings,
			ResT<MeshRenderResource> _render, ResT<SceneTargets> _targets,
			ResMutT<RaySceneResource> _scene, ResMutT<GraphicsStatsResource> _stats)
		{
			if (!_settings->bvhDebug || !bgfx::isValid(_scene->boundsProgram) ||
				0 == _frame->width || 0 == _frame->height) { return; }
			FROST_PROFILER_SCOPE("RaySceneSystem::draw", 0xff66aadd);
			_scene->bounds.clear();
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
						if (!visibleBounds(bounds, _frame->frustum)) { continue; }
						const float data[] = { bounds.min.x, bounds.min.y, bounds.min.z,
							float(entry.depth) / 48.0f, bounds.max.x, bounds.max.y, bounds.max.z, _kind };
						_scene->bounds.insert(_scene->bounds.end(), data, data + 8);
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
			else
			{
				collect(_render->trees[0], NULL, 0.0f);
				collect(_render->trees[1], NULL, 1.0f);
			}
			bgfx::setViewRect(kRenderPassBvh, 0, 0, _frame->width, _frame->height);
			bgfx::setViewFrameBuffer(kRenderPassBvh, _targets->lighting);
			bgfx::setViewClear(kRenderPassBvh, BGFX_CLEAR_NONE);
			bgfx::setViewTransform(kRenderPassBvh, _frame->view, _frame->projection);
			const uint32_t total = uint32_t(_scene->bounds.size() / 8);
			uint32_t begin = 0;
			while (begin < total)
			{
				const uint32_t count = bgfx::getAvailInstanceDataBuffer(total - begin, 32);
				if (0 == count) { break; }
				bgfx::InstanceDataBuffer instances;
				bgfx::allocInstanceDataBuffer(&instances, count, 32);
				memCopy(instances.data, _scene->bounds.data() + begin * 8, count * 32);
				const float parameters[] = { 1.0f / max(_frame->exposure, 0.0001f), 0, 0, 0 };
				bgfx::setUniform(_scene->boundsParameters, parameters);
				bgfx::setVertexBuffer(0, _scene->boundsVertices);
				bgfx::setIndexBuffer(_scene->boundsIndices);
				bgfx::setInstanceDataBuffer(&instances);
				bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_PT_LINES |
					(_settings->bvhDebugXray ? 0 : BGFX_STATE_DEPTH_TEST_LEQUAL));
				bgfx::submit(kRenderPassBvh, _scene->boundsProgram);
				begin += count;
			}
			_stats->bvhDebugNodes = begin;
		}
		static void shutdown(ResMutT<RaySceneResource> _scene)
		{
			if (bgfx::isValid(_scene->boundsProgram)) { bgfx::destroy(_scene->boundsProgram); }
			if (bgfx::isValid(_scene->boundsParameters)) { bgfx::destroy(_scene->boundsParameters); }
			if (bgfx::isValid(_scene->boundsVertices)) { bgfx::destroy(_scene->boundsVertices); }
			if (bgfx::isValid(_scene->boundsIndices)) { bgfx::destroy(_scene->boundsIndices); }
			if (bgfx::isValid(_scene->buffer)) { bgfx::destroy(_scene->buffer); }
			if (bgfx::isValid(_scene->output)) { bgfx::destroy(_scene->output); }
			if (bgfx::isValid(_scene->query)) { bgfx::destroy(_scene->query); }
			if (bgfx::isValid(_scene->debug)) { bgfx::destroy(_scene->debug); }
			if (bgfx::isValid(_scene->parameters)) { bgfx::destroy(_scene->parameters); }
			if (bgfx::isValid(_scene->inverseViewProjection))
			{
				bgfx::destroy(_scene->inverseViewProjection);
			}
		}
	};

} // namespace frost

#endif // FROST_GRAPHICS_RAY_SCENE_H
