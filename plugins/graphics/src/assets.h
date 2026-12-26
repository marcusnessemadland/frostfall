/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_GRAPHICS_ASSETS_H_HEADER_GUARD
#define FROST_PLUGIN_GRAPHICS_ASSETS_H_HEADER_GUARD

#include <frost/profiler.h>
#include <graphics/plugin.h>

#include <bgfx/bgfx.h>

#include <frost/handlealloc.h>
#include "mesh_bvh.h"


namespace frost
{
	struct TextureRef
	{
		Guid guid;
		bgfx::TextureHandle texture = BGFX_INVALID_HANDLE;
		uint32_t refCount = 0;
		bool srgb = false;
		uint8_t minAlpha = 0; // Conservative lower bound across all mip levels.
		uint32_t width = 0, height = 0, rayOffset = UINT32_MAX;
		std::vector<uint32_t>
			alpha; // Four base-level alpha texels per word, shared by CPU/compute rays.
		std::vector<uint32_t> rayTexels; // Prefiltered RGBA8 mip tail for diffuse ray shading.
		uint32_t rayColorOffset = UINT32_MAX;
		uint16_t rayWidth = 0, rayHeight = 0;
		uint8_t rayMips = 0;
	};

	struct TextureContext
	{
		AllocatorI* allocator;
		HandleAlloc* handles;
		TextureRef* refs;
		bgfx::TextureHandle white = BGFX_INVALID_HANDLE;
		bgfx::TextureHandle normal = BGFX_INVALID_HANDLE;
	};

	static TextureContext* s_textureContext = NULL;

	static TextureRef* getTextureRef(TextureHandle _handle)
	{
		return NULL != s_textureContext
			&& _handle.idx < s_textureContext->handles->getMaxHandles()
			&& s_textureContext->handles->isValid(_handle.idx)
			? &s_textureContext->refs[_handle.idx] : NULL;
	}

	Guid getGuid(TextureHandle _handle)
	{
		const TextureRef* texture = getTextureRef(_handle);
		return NULL != texture ? texture->guid : Guid{};
	}

	void addRef(TextureHandle _handle)
	{
		TextureRef* texture = getTextureRef(_handle);
		++texture->refCount;
	}

	void release(TextureHandle _handle)
	{
		if (!isValid(_handle)) { return; }
		TextureRef* texture = getTextureRef(_handle);
		if (0 == --texture->refCount)
		{
			bgfx::destroy(texture->texture);
			*texture = TextureRef{};
			s_textureContext->handles->free(_handle.idx);
		}
	}


	struct MaterialRef
	{
		Guid guid;
		MaterialCreate desc;
		uint32_t batch = 0, shadowBatch = 0;
		uint32_t refCount = 0;
		bgfx::TextureHandle textures[MaterialTexture::Count] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
		uint32_t samplers[MaterialTexture::Count] = {};
		float parameters[4] = { 0.0f, 1.0f, 1.0f, 1.0f };
		float emissive[4] = { 0, 0, 0, 0.5f };
		float flags[4] = {};
		uint64_t state = BGFX_STATE_CULL_CCW;
		bool masked = false;
	};

	struct MaterialUniforms
	{
		bgfx::UniformHandle samplers[MaterialTexture::Count];
		bgfx::UniformHandle u_materialBaseColor = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_materialParameters = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_materialEmissive = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle u_materialFlags = BGFX_INVALID_HANDLE;
	};

	struct MaterialContext
	{
		AllocatorI* allocator;
		HandleAlloc* handles;
		MaterialRef* refs;
		uint32_t nextBatch;
		MaterialUniforms uniforms;
	};

	static MaterialContext* s_materialContext = NULL;

	static MaterialRef* getMaterialRef(MaterialHandle _handle)
	{
		return NULL != s_materialContext
			&& _handle.idx < s_materialContext->handles->getMaxHandles()
			&& s_materialContext->handles->isValid(_handle.idx)
			? &s_materialContext->refs[_handle.idx] : NULL;
	}

	static void prepareMaterial(MaterialRef& _material)
	{
		const MaterialCreate& desc = _material.desc;
		float alpha = desc.baseColor[3];
		for (uint8_t ii = 0; ii < MaterialTexture::Count; ++ii)
		{
			const TextureRef* texture = getTextureRef(desc.textures[ii]);
			_material.textures[ii] = NULL != texture ? texture->texture : bgfx::TextureHandle{ bgfx::kInvalidHandle };
			if (MaterialTexture::BaseColor == ii && NULL != texture) { alpha *= float(texture->minAlpha) / 255.0f; }
			const uint32_t flags = desc.samplers[ii];
			uint32_t sampler = 0;
			if (0 != (flags & TextureSampler::ClampU)) { sampler |= BGFX_SAMPLER_U_CLAMP; }
			if (0 != (flags & TextureSampler::ClampV)) { sampler |= BGFX_SAMPLER_V_CLAMP; }
			if (0 != (flags & TextureSampler::MirrorU)) { sampler |= BGFX_SAMPLER_U_MIRROR; }
			if (0 != (flags & TextureSampler::MirrorV)) { sampler |= BGFX_SAMPLER_V_MIRROR; }
			if (0 != (flags & TextureSampler::Point)) { sampler |= BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT; }
			if (0 != (flags & TextureSampler::Anisotropic)) { sampler |= BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC; }
			_material.samplers[ii] = sampler;
		}
		_material.masked = 0 != (desc.flags & MaterialFlags::Masked) && alpha < desc.alphaCutoff;
		_material.state = 0 != (desc.flags & MaterialFlags::DoubleSided) ? 0 : BGFX_STATE_CULL_CCW;
		_material.flags[0] = _material.masked ? 1.0f : 0.0f;
		_material.flags[1] = 0 != (desc.flags & MaterialFlags::DoubleSided) ? 1.0f : 0.0f;
		const float parameters[] = { desc.metallic, desc.roughness, desc.normalScale, desc.occlusionStrength };
		const float emissive[] = { desc.emissive.x * desc.emissiveStrength,
			desc.emissive.y * desc.emissiveStrength, desc.emissive.z * desc.emissiveStrength, desc.alphaCutoff };
		memCopy(_material.parameters, parameters, sizeof(parameters));
		memCopy(_material.emissive, emissive, sizeof(emissive));
	}

	MaterialHandle createMaterial(const MaterialCreate& _desc, Error* _err)
	{
		FROST_PROFILER_SCOPE("createMaterial", 0xff66aadd);
		FROST_ERROR_SCOPE(_err);
		MaterialHandle handle;
		if (!_err->isOk()) { return handle; }
		handle.idx = s_materialContext->handles->alloc();
		if (!isValid(handle))
		{
			FROST_ERROR_SET(_err, kErrorMaterialCreate, "Material handle capacity has been reached.");
			return handle;
		}
		MaterialRef& material = s_materialContext->refs[handle.idx];
		material.desc = _desc;
		prepareMaterial(material);
		material.refCount = 1;
		material.batch = s_materialContext->nextBatch++;
		material.shadowBatch = material.batch;
		// Build batch identity once when a material is created, never inside draw sorting.
		for (uint16_t ii = 0; ii < s_materialContext->handles->getNumHandles(); ++ii)
		{
			const uint16_t index = s_materialContext->handles->getHandleAt(ii);
			if (index == handle.idx) { continue; }
			const MaterialRef& other = s_materialContext->refs[index];
			const MaterialCreate& desc = other.desc;
			const bool sameBase = 0 == memCmp(desc.baseColor, _desc.baseColor, sizeof(desc.baseColor))
				&& desc.alphaCutoff == _desc.alphaCutoff && desc.textures[0].idx == _desc.textures[0].idx && desc.samplers[0] == _desc.samplers[0];
			if (sameBase) { material.shadowBatch = other.shadowBatch; }
			if (sameBase && desc.flags == _desc.flags
				&& 0 == memCmp(desc.textures, _desc.textures, sizeof(desc.textures))
				&& 0 == memCmp(desc.samplers, _desc.samplers, sizeof(desc.samplers))
				&& 0 == memCmp(&desc.emissive, &_desc.emissive, sizeof(desc.emissive))
				&& desc.emissiveStrength == _desc.emissiveStrength && desc.metallic == _desc.metallic
				&& desc.roughness == _desc.roughness && desc.normalScale == _desc.normalScale && desc.occlusionStrength == _desc.occlusionStrength)
			{
				material.batch = other.batch;
			}
		}
		for (TextureHandle texture : _desc.textures)
		{
			if (isValid(texture)) { addRef(texture); }
		}
		return handle;
	}

	Guid getGuid(MaterialHandle _handle)
	{
		const MaterialRef* material = getMaterialRef(_handle);
		return NULL != material ? material->guid : Guid{};
	}

	void addRef(MaterialHandle _handle)
	{
		MaterialRef* material = getMaterialRef(_handle);
		++material->refCount;
	}

	static void destroyMaterial(MaterialRef& _material)
	{
		for (TextureHandle texture : _material.desc.textures)
		{
			if (isValid(texture)) { release(texture); }
		}
		_material = MaterialRef{};
	}

	void release(MaterialHandle _handle)
	{
		if (!isValid(_handle)) { return; }
		MaterialRef* material = getMaterialRef(_handle);
		if (0 == --material->refCount)
		{
			destroyMaterial(*material);
			s_materialContext->handles->free(_handle.idx);
		}
	}


	// CPU geometry is shared by rasterization and software rays.
	struct MeshSection
	{
		bgfx::VertexBufferHandle vertexBuffer = BGFX_INVALID_HANDLE;
		bgfx::IndexBufferHandle indexBuffer = BGFX_INVALID_HANDLE;
		bgfx::VertexLayout layout;
		Aabb bounds;
		const Memory* vertices = NULL;
		const Memory* indices = NULL;
		uint32_t numVertices = 0, numIndices = 0;
		uint16_t materialSlot = 0;
	};

	struct MeshLod
	{
		MeshSection* sections = NULL;
		uint32_t numSections = 0, boundsOffset = 0; // Offset into flattened instance bounds.
	};

	struct MeshGeometry
	{
		MeshGeometry* next = NULL;
		MeshBvh rays;
		MeshSkinView skin;
		uint32_t rayOffset = 0;
		Aabb bounds;
		char** materialNames = NULL; // Shared immutable slot metadata.
		MeshLod* lods = NULL;
		uint64_t hash[2] = {};
		uint32_t refCount = 0;
		uint16_t numLods = 0;
		uint16_t numMaterials = 0;
	};

	struct MeshMaterialBinding
	{
		MaterialHandle handle;
		const MaterialRef* material;
	};
	static MeshMaterialBinding meshMaterialBinding(MaterialHandle _handle)
	{
		static const MaterialRef fallback;
		return { _handle, isValid(_handle) ? getMaterialRef(_handle) : &fallback };
	}

	struct MeshRef
	{
		Guid       guid;
		MeshGeometry* geometry = NULL;
		uint32_t rayOffset = 0, revision = 0;
		MeshLod* lods = NULL; // Highest detail first; all levels share material slots.
		MeshMaterialBinding* materials = NULL;
		char** materialNames = NULL; // Alias of geometry metadata; owned locally only during loading.
		uint16_t numMaterials = 0;
		uint16_t numLods = 0;
		uint32_t   refCount = 0;
	};

	struct MeshContext
	{
		AllocatorI*  allocator;
		HandleAlloc* handles;
		MeshRef*     refs;
		MeshGeometry* geometries[256];
		uint32_t numGeometries, revision;
		uint64_t bvhBytes;
	};

	static MeshContext* s_meshContext = NULL;

	static MeshRef* getMeshRef(MeshHandle _handle)
	{
		return NULL != s_meshContext
			&& _handle.idx < s_meshContext->handles->getMaxHandles()
			&& s_meshContext->handles->isValid(_handle.idx)
			? &s_meshContext->refs[_handle.idx] : NULL;
	}


	static void uploadMeshLods(MeshLod* _lods, uint16_t _numLods)
	{
		for (uint16_t level = 0; level < _numLods; ++level)
		{
			MeshLod& lod = _lods[level];
			for (uint32_t ii = 0; ii < lod.numSections; ++ii)
			{
				MeshSection& section = lod.sections[ii];
				section.vertexBuffer = bgfx::createVertexBuffer(bgfx::copy(section.vertices->data, section.vertices->size), section.layout);
				section.indexBuffer = bgfx::createIndexBuffer(bgfx::copy(section.indices->data, section.indices->size), section.indices->size / section.numIndices == 4 ? BGFX_BUFFER_INDEX32 : BGFX_BUFFER_NONE);
			}
		}
	}

	static void destroyMeshLods(MeshLod* _lods, uint16_t _numLods)
	{
		AllocatorI* allocator = s_meshContext->allocator;
		for (uint16_t lodIndex = 0; NULL != _lods && lodIndex < _numLods; ++lodIndex)
		{
			MeshLod& lod = _lods[lodIndex];
			for (uint32_t ii = 0; NULL != lod.sections && ii < lod.numSections; ++ii)
			{
				MeshSection& group = lod.sections[ii];
				if (bgfx::isValid(group.vertexBuffer)) { bgfx::destroy(group.vertexBuffer); }
				if (bgfx::isValid(group.indexBuffer)) { bgfx::destroy(group.indexBuffer); }
				release(group.vertices);
				release(group.indices);
			}
			free(allocator, lod.sections);
		}
		free(allocator, _lods);
	}

	static void releaseGeometry(MeshGeometry* _geometry)
	{
		if (0 != --_geometry->refCount) { return; }
		MeshGeometry** entry = &s_meshContext->geometries[_geometry->hash[0] & 255];
		while (*entry != _geometry) { entry = &(*entry)->next; }
		*entry = _geometry->next;
		--s_meshContext->numGeometries;
		s_meshContext->bvhBytes -= meshBvhBytes(_geometry->rays);
		destroyMeshLods(_geometry->lods, _geometry->numLods);
		for (uint16_t ii = 0; ii < _geometry->numMaterials; ++ii) { free(s_meshContext->allocator, _geometry->materialNames[ii]); }
		free(s_meshContext->allocator, _geometry->materialNames);
		free(s_meshContext->allocator, const_cast<MeshSkinBinding*>(_geometry->skin.bindings));
		_geometry->~MeshGeometry();
		free(s_meshContext->allocator, _geometry);
	}

	static void destroyMesh(MeshRef& _mesh)
	{
		// The geometry owns GPU buffers. An asset owns only its material bindings.
		if (NULL != _mesh.geometry) { releaseGeometry(_mesh.geometry); }
		else
		{
			destroyMeshLods(_mesh.lods, _mesh.numLods);
			for (uint16_t ii = 0; ii < _mesh.numMaterials; ++ii) { free(s_meshContext->allocator, _mesh.materialNames[ii]); }
			free(s_meshContext->allocator, _mesh.materialNames);
		}
		AllocatorI* allocator = s_meshContext->allocator;
		for (uint16_t ii = 0; ii < _mesh.numMaterials; ++ii)
		{
			release(_mesh.materials[ii].handle);
		}
		free(allocator, _mesh.materials);
		_mesh = MeshRef{};
	}

	MeshHandle createMesh(MeshHandle _source, const MaterialHandle* _materials, uint16_t _numMaterials, Error* _err)
	{
		FROST_PROFILER_SCOPE("createMeshVariant", 0xff66aadd);
		FROST_ERROR_SCOPE(_err);
		const MeshRef* source = getMeshRef(_source);
		if (!_err->isOk()) { return {}; }
		if (NULL == source || _numMaterials > source->numMaterials || (_numMaterials != 0 && NULL == _materials))
		{
			FROST_ERROR_SET(_err, kErrorMeshCreate, "Mesh variant requires a live source and valid material slots."); return {};
		}
		for (uint16_t ii = 0; ii < _numMaterials; ++ii)
		{
			if (isValid(_materials[ii]) && NULL == getMaterialRef(_materials[ii]))
			{
				FROST_ERROR_SET(_err, kErrorMeshCreate, "Mesh variant material is not live."); return {};
			}
		}
		MeshHandle handle{ s_meshContext->handles->alloc() };
		if (!isValid(handle)) { FROST_ERROR_SET(_err, kErrorMeshCreate, "Mesh capacity exhausted."); return {}; }
		MeshRef mesh;
		mesh.guid = source->guid; mesh.geometry = source->geometry; ++mesh.geometry->refCount;
		mesh.lods = source->lods; mesh.numLods = source->numLods;
		mesh.numMaterials = source->numMaterials;
		mesh.materialNames = source->materialNames;
		mesh.materials = (MeshMaterialBinding*)alloc(s_meshContext->allocator, mesh.numMaterials * sizeof(MeshMaterialBinding));
		for (uint16_t ii = 0; ii < mesh.numMaterials; ++ii)
		{
			mesh.materials[ii] = ii < _numMaterials && isValid(_materials[ii]) ? meshMaterialBinding(_materials[ii]) : source->materials[ii];
			if (isValid(mesh.materials[ii].handle)) { addRef(mesh.materials[ii].handle); }
		}
		mesh.refCount = 1;
		mesh.revision = ++s_meshContext->revision;
		s_meshContext->refs[handle.idx] = mesh;
		return handle;
	}

	uint16_t getMeshMaterialCount(MeshHandle _handle)
	{
		const MeshRef* mesh = getMeshRef(_handle);
		return NULL != mesh ? mesh->numMaterials : 0;
	}

	StringView getMeshMaterialName(MeshHandle _handle, uint16_t _slot)
	{
		const MeshRef* mesh = getMeshRef(_handle);
		return NULL != mesh && _slot < mesh->numMaterials ? StringView(mesh->materialNames[_slot]) : StringView();
	}

	MeshSkinView getMeshSkin(MeshHandle _handle)
	{
		const MeshRef* mesh = getMeshRef(_handle);
		return NULL != mesh ? mesh->geometry->skin : MeshSkinView{};
	}

	Guid getGuid(MeshHandle _handle)
	{
		const MeshRef* mesh = getMeshRef(_handle);
		return NULL != mesh ? mesh->guid : Guid{};
	}

	void addRef(MeshHandle _handle)
	{
		MeshRef* mesh = getMeshRef(_handle);
		++mesh->refCount;
	}

	void release(MeshHandle _handle)
	{
		if (!isValid(_handle) )
		{
			return;
		}
		MeshRef* mesh = getMeshRef(_handle);
		if (0 == --mesh->refCount)
		{
			destroyMesh(*mesh);
			++s_meshContext->revision;
			s_meshContext->handles->free(_handle.idx);
		}
	}

	struct TextureSystem
	{
		static void startup(World& _world, ResT<GraphicsDesc> _graphics)
		{
			FROST_PROFILER_SCOPE("TextureSystem::startup", 0xff66aadd);

			AllocatorI* allocator = _world.getAllocator();
			TextureContext* context = (TextureContext*)alloc(allocator, sizeof(TextureContext) );
			TextureRef* refs = (TextureRef*)alloc(allocator, sizeof(TextureRef) * _graphics->maxTextures);

			void* handles = alloc(allocator, sizeof(HandleAlloc) + 2 * _graphics->maxTextures * sizeof(uint16_t) );

			context->allocator = allocator;
			context->handles = FROST_PLACEMENT_NEW(handles, HandleAlloc)(_graphics->maxTextures);
			context->refs = refs;

			for (uint16_t ii = 0; ii < _graphics->maxTextures; ++ii)
			{
				FROST_PLACEMENT_NEW(&refs[ii], TextureRef)();
			}
			const uint32_t white = UINT32_C(0xffffffff);
			const uint8_t normal[] = { 128, 128, 255, 255 };
			context->white = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, 0, bgfx::copy(&white, sizeof(white)));
			context->normal = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, 0, bgfx::copy(normal, sizeof(normal)));
			s_textureContext = context;
		}

		static void shutdown()
		{
			FROST_PROFILER_SCOPE("TextureSystem::shutdown", 0xff66aadd);
			while (0 != s_textureContext->handles->getNumHandles() )
			{
				const uint16_t idx = s_textureContext->handles->getHandleAt(0);
				bgfx::destroy(s_textureContext->refs[idx].texture);
				s_textureContext->handles->free(idx);
			}

			bgfx::destroy(s_textureContext->white);
			bgfx::destroy(s_textureContext->normal);
			AllocatorI* allocator = s_textureContext->allocator;
			for (uint16_t ii = 0; ii < s_textureContext->handles->getMaxHandles(); ++ii)
			{
				s_textureContext->refs[ii].~TextureRef();
			}
			destroyHandleAlloc(allocator, s_textureContext->handles);
			free(allocator, s_textureContext->refs);
			free(allocator, s_textureContext);
			s_textureContext = NULL;
		}
	};

	struct MaterialSystem
	{
		static void startup(World& _world, ResT<GraphicsDesc> _graphics)
		{
			FROST_PROFILER_SCOPE("MaterialSystem::startup", 0xff66aadd);

			AllocatorI* allocator = _world.getAllocator();
			MaterialContext* context = (MaterialContext*)alloc(allocator, sizeof(MaterialContext) );
			MaterialRef* refs = (MaterialRef*)alloc(allocator, sizeof(MaterialRef) * _graphics->maxMaterials);

			void* handles = alloc(allocator, sizeof(HandleAlloc) + 2 * _graphics->maxMaterials * sizeof(uint16_t) );

			context->allocator = allocator;
			context->handles = FROST_PLACEMENT_NEW(handles, HandleAlloc)(_graphics->maxMaterials);
			context->refs = refs;

			for (uint16_t ii = 0; ii < _graphics->maxMaterials; ++ii)
			{
				FROST_PLACEMENT_NEW(&refs[ii], MaterialRef)();
			}
			context->nextBatch = 1;
			s_materialContext = context;
			const char* samplers[MaterialTexture::Count] =
			{
				"s_baseColorMap",
				"s_normalMap",
				"s_metallicRoughnessMap",
				"s_occlusionMap",
				"s_emissiveMap"
			};
			for (uint32_t ii = 0; ii < MaterialTexture::Count; ++ii)
			{
				context->uniforms.samplers[ii] = bgfx::createUniform(samplers[ii], bgfx::UniformType::Sampler);
			}

			context->uniforms.u_materialBaseColor = bgfx::createUniform("u_materialBaseColor", bgfx::UniformType::Vec4);
			context->uniforms.u_materialParameters = bgfx::createUniform("u_materialParameters", bgfx::UniformType::Vec4);
			context->uniforms.u_materialEmissive = bgfx::createUniform("u_materialEmissive", bgfx::UniformType::Vec4);
			context->uniforms.u_materialFlags = bgfx::createUniform("u_materialFlags", bgfx::UniformType::Vec4);


		}

		static void shutdown()
		{
			FROST_PROFILER_SCOPE("MaterialSystem::shutdown", 0xff66aadd);
			while (0 != s_materialContext->handles->getNumHandles() )
			{
				const uint16_t idx = s_materialContext->handles->getHandleAt(0);
				destroyMaterial(s_materialContext->refs[idx]);
				s_materialContext->handles->free(idx);
			}

			for (auto sampler : s_materialContext->uniforms.samplers)
			{
				bgfx::destroy(sampler);
			}

			bgfx::destroy(s_materialContext->uniforms.u_materialBaseColor);
			bgfx::destroy(s_materialContext->uniforms.u_materialParameters);
			bgfx::destroy(s_materialContext->uniforms.u_materialEmissive);
			bgfx::destroy(s_materialContext->uniforms.u_materialFlags);
			AllocatorI* allocator = s_materialContext->allocator;
			destroyHandleAlloc(allocator, s_materialContext->handles);
			free(allocator, s_materialContext->refs);
			free(allocator, s_materialContext);
			s_materialContext = NULL;
		}
	};

	struct MeshSystem
	{
		static void startup(World& _world, ResT<GraphicsDesc> _graphics)
		{
			FROST_PROFILER_SCOPE("MeshSystem::startup", 0xff66aadd);

			AllocatorI* allocator = _world.getAllocator();
			MeshContext* context = (MeshContext*)alloc(allocator, sizeof(MeshContext) );
			MeshRef* refs = (MeshRef*)alloc(allocator, sizeof(MeshRef) * _graphics->maxMeshes);

			void* handles = alloc(allocator, sizeof(HandleAlloc) + 2 * _graphics->maxMeshes * sizeof(uint16_t) );

			context->allocator = allocator;
			context->handles = FROST_PLACEMENT_NEW(handles, HandleAlloc)(_graphics->maxMeshes);
			context->refs = refs;
			memSet(context->geometries, 0, sizeof(context->geometries));
			context->numGeometries = 0;
			context->revision = 0;
			context->bvhBytes = 0;

			for (uint16_t ii = 0; ii < _graphics->maxMeshes; ++ii)
			{
				FROST_PLACEMENT_NEW(&refs[ii], MeshRef)();
			}
			s_meshContext = context;
		}

		static void shutdown()
		{
			FROST_PROFILER_SCOPE("MeshSystem::shutdown", 0xff66aadd);
			while (0 != s_meshContext->handles->getNumHandles() )
			{
				const uint16_t idx = s_meshContext->handles->getHandleAt(0);
				destroyMesh(s_meshContext->refs[idx]);
				s_meshContext->handles->free(idx);
			}

			AllocatorI* allocator = s_meshContext->allocator;
			destroyHandleAlloc(allocator, s_meshContext->handles);
			free(allocator, s_meshContext->refs);
			free(allocator, s_meshContext);
			s_meshContext = NULL;
		}
	};

} // namespace frost

#endif // FROST_PLUGIN_GRAPHICS_ASSETS_H_HEADER_GUARD
