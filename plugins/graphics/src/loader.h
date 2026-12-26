/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef FROST_GRAPHICS_LOADER_H
#define FROST_GRAPHICS_LOADER_H

#include "assets.h"
#include <bimg/bimg.h>
#include <bx/allocator.h>
#include <bx/error.h>
#include <frost/readerwriter.h>
#include <frost/hash.h>
#include <meshoptimizer/src/meshoptimizer.h>

#include "skin/skin_io.h"

namespace frost
{
	static TextureHandle textureCreate(const Memory* _mem, Error* _err)
	{
		TextureHandle handle;
		if (!_err->isOk()) { return handle; }
		if (NULL == s_textureContext)
		{
			FROST_ERROR_SET(_err, kErrorTextureCreate, "Texture creation requires graphics startup.");
			return handle;
		}
		AssetHeader header;
		if (!readAssetHeader(_mem, &header, _err)) { return handle; }
		if (kAssetTypeTexture != header.type || kTextureVersion != header.payloadVersion || 0 != header.dependencyCount)
		{
			FROST_ERROR_SET(_err, kErrorTextureFormat, "Texture asset type, version, or dependencies are unsupported.");
			return handle;
		}
		MemoryReader reader((const uint8_t*)_mem->data + header.payloadOffset, header.payloadSize);
		uint32_t flags = 0;
		readHE(&reader, flags, true, _err);
		if (!_err->isOk() || 0 != (flags & ~uint32_t(TextureAssetFlags::Srgb | 0xff00u)))
		{
			FROST_ERROR_SET(_err, kErrorTextureFormat, "Texture flags are invalid.");
			return handle;
		}
		const uint8_t* data = (const uint8_t*)_mem->data + header.payloadOffset + 4;
		const uint32_t size = header.payloadSize - 4;
		const bool srgb = 0 != (flags & TextureAssetFlags::Srgb);
		bimg::ImageContainer image = {};
		bx::Error imageError;
		if (size < 128 || 0 != memCmp(data, "DDS ", 4)
			|| !bimg::imageParse(image, data, size, &imageError)
			|| 0 == image.m_width || 0 == image.m_height || UINT16_MAX < image.m_width || UINT16_MAX < image.m_height
			|| image.m_cubeMap || 1 != image.m_numLayers || 1 < image.m_depth
			|| !bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::Enum(image.m_format), srgb ? BGFX_TEXTURE_SRGB : 0))
		{
			FROST_ERROR_SET(_err, kErrorTextureFormat, "Texture requires a supported 2D DDS image.");
			return handle;
		}
		const uint8_t minAlpha = uint8_t(flags >> 8);
		// Validate every mip before handing the container to the backend.
		for (uint8_t ii = 0; ii < image.m_numMips; ++ii)
		{
			bimg::ImageMip mip;
			if (!bimg::imageGetRawData(image, 0, ii, data, size, mip))
			{
				FROST_ERROR_SET(_err, kErrorTextureFormat, "Texture mip data is truncated.");
				return handle;
			}
		}
		handle.idx = s_textureContext->handles->alloc();
		if (!isValid(handle))
		{
			FROST_ERROR_SET(_err, kErrorTextureCreate, "Texture handle capacity has been reached.");
			return handle;
		}
		TextureRef texture;
		texture.guid = header.guid;
		texture.srgb = srgb;
		texture.minAlpha = minAlpha;
		texture.texture = bgfx::createTexture(bgfx::copy(data, size), srgb ? BGFX_TEXTURE_SRGB : 0, 0);
		if (!bgfx::isValid(texture.texture))
		{
			s_textureContext->handles->free(handle.idx);
			FROST_ERROR_SET(_err, kErrorTextureCreate, "Unable to create the texture.");
			return TextureHandle{};
		}
		texture.width = image.m_width;
		texture.height = image.m_height;
		if (minAlpha < 255)
		{
			bimg::ImageMip mip;
			bimg::imageGetRawData(image, 0, 0, data, size, mip);
			std::vector<uint8_t> rgba(size_t(mip.m_width) * mip.m_height * 4);
			bx::DefaultAllocator allocator;
			bimg::imageDecodeToRgba8(&allocator, rgba.data(), mip.m_data, mip.m_width, mip.m_height,
				mip.m_width * 4, mip.m_format);
			texture.alpha.resize((size_t(image.m_width) * image.m_height + 3) / 4, 0);
			for (uint32_t y = 0; y < image.m_height; ++y)
			{
				for (uint32_t x = 0; x < image.m_width; ++x)
				{
					const uint32_t index = y * image.m_width + x;
					texture.alpha[index / 4] |=
						uint32_t(rgba[(size_t(y) * mip.m_width + x) * 4 + 3]) << ((index % 4) * 8);
				}
			}
		}
		// Diffuse rays have a wide footprint. Retain the cooked mip tail instead of
		// duplicating full-resolution raster textures in the software scene buffer.
		for (uint8_t ii = 0; ii < image.m_numMips; ++ii)
		{
			bimg::ImageMip mip;
			bimg::imageGetRawData(image, 0, ii, data, size, mip);
			if (max(mip.m_width, mip.m_height) > 128 && ii + 1 < image.m_numMips) { continue; }
			if (0 == texture.rayMips)
			{
				texture.rayWidth = uint16_t(max(1u, image.m_width >> ii));
				texture.rayHeight = uint16_t(max(1u, image.m_height >> ii));
			}
			std::vector<uint32_t> rgba(size_t(mip.m_width) * mip.m_height);
			bx::DefaultAllocator allocator;
			bimg::imageDecodeToRgba8(&allocator, rgba.data(), mip.m_data, mip.m_width,
				mip.m_height, mip.m_width * 4, mip.m_format);
			const uint32_t width = max(1u, image.m_width >> ii);
			const uint32_t height = max(1u, image.m_height >> ii);
			for (uint32_t y = 0; y < height; ++y)
			{
				texture.rayTexels.insert(texture.rayTexels.end(), rgba.data() + y * mip.m_width,
					rgba.data() + y * mip.m_width + width);
			}
			++texture.rayMips;
		}
		texture.refCount = 1;
		s_textureContext->refs[handle.idx] = std::move(texture);
		return handle;
	}

	TextureHandle createTexture(const Memory* _mem, Error* _err)
	{
		FROST_PROFILER_SCOPE("createTexture", 0xff66aadd);
		FROST_ERROR_SCOPE(_err);
		const TextureHandle handle = textureCreate(_mem, _err);
		release(_mem);
		return handle;
	}


	static bool validateMaterial(const MaterialCreate& _desc, Error* _err)
	{
		for (float value : _desc.baseColor)
		{
			if (!isFinite(value) || value < 0.0f || value > 1.0f)
			{
				FROST_ERROR_SET(_err, kErrorMaterialFormat, "Base color factors must be in [0, 1].");
				return false;
			}
		}
		const float positive[] = { _desc.emissive.x, _desc.emissive.y, _desc.emissive.z, _desc.emissiveStrength, _desc.normalScale };
		for (float value : positive)
		{
			if (!isFinite(value) || value < 0.0f)
			{
				FROST_ERROR_SET(_err, kErrorMaterialFormat, "Emissive and normal factors must be finite and nonnegative.");
				return false;
			}
		}
		const float unit[] = { _desc.metallic, _desc.roughness, _desc.occlusionStrength, _desc.alphaCutoff };
		for (float value : unit)
		{
			if (!isFinite(value) || value < 0.0f || value > 1.0f)
			{
				FROST_ERROR_SET(_err, kErrorMaterialFormat, "Material parameters must be in [0, 1].");
				return false;
			}
		}
		if (0 != (_desc.flags & ~uint32_t(MaterialFlags::Masked | MaterialFlags::DoubleSided)))
		{
			FROST_ERROR_SET(_err, kErrorMaterialFormat, "Material flags are unsupported.");
			return false;
		}
		for (uint32_t ii = 0; ii < MaterialTexture::Count; ++ii)
		{
			const uint32_t sampler = _desc.samplers[ii];
			if (0 != (sampler & ~0x3fu) || (0 != (sampler & TextureSampler::ClampU) && 0 != (sampler & TextureSampler::MirrorU))
				|| (0 != (sampler & TextureSampler::ClampV) && 0 != (sampler & TextureSampler::MirrorV))
				|| (0 != (sampler & TextureSampler::Point) && 0 != (sampler & TextureSampler::Anisotropic)))
			{
				FROST_ERROR_SET(_err, kErrorMaterialFormat, "Material sampler flags are invalid.");
				return false;
			}
			if (!isValid(_desc.textures[ii])) { continue; }
			const TextureRef* texture = getTextureRef(_desc.textures[ii]);
			const bool color = MaterialTexture::BaseColor == ii || MaterialTexture::Emissive == ii;
			if (NULL == texture || (!color && texture->srgb))
			{
				FROST_ERROR_SET(_err, kErrorMaterialFormat, "Material requires live textures; normal and parameter textures must be linear.");
				return false;
			}
		}
		return true;
	}


	static float readAssetFloat(MemoryReader& _reader, Error* _err)
	{
		uint32_t bits = 0;
		readHE(&_reader, bits, true, _err);
		float value;
		memCopy(&value, &bits, sizeof(value));
		return value;
	}

	static MaterialHandle materialCreate(const Memory* _mem, const TextureHandle* _textures, uint16_t _numTextures, Error* _err)
	{
		MaterialHandle handle;
		if (!_err->isOk()) { return handle; }
		AssetHeader header;
		if (!readAssetHeader(_mem, &header, _err)) { return handle; }
		if (kAssetTypeMaterial != header.type || kMaterialVersion != header.payloadVersion || kMaterialPayloadSize != header.payloadSize
			|| _numTextures != header.dependencyCount || (0 != _numTextures && NULL == _textures))
		{
			FROST_ERROR_SET(_err, kErrorMaterialFormat, "Material asset type, version, payload, or dependency count is invalid.");
			return handle;
		}
		for (uint16_t ii = 0; ii < _numTextures; ++ii)
		{
			AssetDependency dependency;
			if (!readAssetDependency(_mem, ii, &dependency, _err)) { return handle; }
			const TextureRef* texture = getTextureRef(_textures[ii]);
			if (kAssetTypeTexture != dependency.type || NULL == texture || texture->guid != dependency.guid)
			{
				FROST_ERROR_SET(_err, kErrorMaterialFormat, "Resolved material texture does not match its dependency GUID.");
				return handle;
			}
		}
		MemoryReader reader((const uint8_t*)_mem->data + header.payloadOffset, header.payloadSize);
		MaterialCreate desc;
		for (float& value : desc.baseColor) { value = readAssetFloat(reader, _err); }
		desc.emissive.x = readAssetFloat(reader, _err);
		desc.emissive.y = readAssetFloat(reader, _err);
		desc.emissive.z = readAssetFloat(reader, _err);
		desc.emissiveStrength = readAssetFloat(reader, _err);
		desc.metallic = readAssetFloat(reader, _err);
		desc.roughness = readAssetFloat(reader, _err);
		desc.normalScale = readAssetFloat(reader, _err);
		desc.occlusionStrength = readAssetFloat(reader, _err);
		readHE(&reader, desc.flags, true, _err);
		desc.alphaCutoff = readAssetFloat(reader, _err);
		for (uint32_t ii = 0; ii < MaterialTexture::Count; ++ii)
		{
			uint32_t index = UINT32_MAX;
			readHE(&reader, index, true, _err);
			readHE(&reader, desc.samplers[ii], true, _err);
			if (UINT32_MAX == index) { continue; }
			if (index >= _numTextures)
			{
				FROST_ERROR_SET(_err, kErrorMaterialFormat, "Material texture dependency index is invalid.");
				return handle;
			}
			desc.textures[ii] = _textures[index];
		}
		if (!validateMaterial(desc, _err)) { return {}; }
		handle = createMaterial(desc, _err);
		if (isValid(handle)) { getMaterialRef(handle)->guid = header.guid; }
		return handle;
	}

	MaterialHandle createMaterial(const Memory* _mem, const TextureHandle* _textures, uint16_t _numTextures, Error* _err)
	{
		FROST_PROFILER_SCOPE("createMaterial", 0xff66aadd);
		FROST_ERROR_SCOPE(_err);
		const MaterialHandle handle = materialCreate(_mem, _textures, _numTextures, _err);
		release(_mem);
		return handle;
	}


	static bool readMeshBounds(MemoryReader& _reader, Aabb& _bounds, Error* _err)
	{
		float values[6] = {};
		for (float& value : values)
		{
			uint32_t bits = 0; readHE(&_reader, bits, true, _err); memCopy(&value, &bits, sizeof(value));
			if (!isFinite(value)) { FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh bounds must be finite."); return false; }
		}
		_bounds = { { values[0], values[1], values[2] }, { values[3], values[4], values[5] } };
		if (values[0] > values[3] || values[1] > values[4] || values[2] > values[5])
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh bounds are invalid."); return false;
		}
		return _err->isOk();
	}

	static char* readMeshString(MemoryReader& _reader, Error* _err)
	{
		uint16_t size = 0;

		readHE(&_reader, size, true, _err);

		if (!_err->isOk() || size > _reader.remaining() )
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh string is truncated.");
			return NULL;
		}

		char* str = (char*)alloc(s_meshContext->allocator, size_t(size) + 1);
		if (NULL == str)
		{
			FROST_ERROR_SET(_err, kErrorMeshCreate, "Unable to allocate a mesh string.");
			return NULL;
		}

		read(&_reader, str, size, _err);
		str[size] = '\0';

		for (uint16_t ii = 0; ii < size; ++ii)
		{
			if ('\0' == str[ii])
			{
				free(s_meshContext->allocator, str);
				FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh string contains an embedded zero.");
				return NULL;
			}
		}

		return str;
	}

	static void meshSkipLayout(bgfx::VertexLayout& _layout, uint16_t _size)
	{
		while (0 != _size)
		{
			const uint8_t step = uint8_t(min<uint16_t>(_size, UINT8_MAX) );
			_layout.skip(step);
			_size -= step;
		}
	}

	static bool readMeshLayout(MemoryReader& _reader, bgfx::VertexLayout& _layout, Error* _err)
	{
		uint16_t stride = 0;
		uint16_t numAttributes = 0;

		readHE(&_reader, stride, true, _err);
		readHE(&_reader, numAttributes, true, _err);

		if (!_err->isOk() || 0 == stride || 0 == numAttributes || bgfx::Attrib::Count < numAttributes
		|| uint32_t(numAttributes) * 8 > _reader.remaining() )
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh vertex layout is invalid.");
			return false;
		}

		_layout.begin(bgfx::RendererType::Noop);
		for (uint16_t ii = 0; ii < numAttributes; ++ii)
		{
			uint8_t attr = 0;
			uint8_t num = 0;
			uint8_t type = 0;
			uint8_t flags = 0;
			uint16_t offset = 0;
			uint16_t reserved = 0;

			read(&_reader, attr, _err);
			read(&_reader, num, _err);
			read(&_reader, type, _err);
			read(&_reader, flags, _err);
			readHE(&_reader, offset, true, _err);
			readHE(&_reader, reserved, true, _err);

			if (bgfx::Attrib::Count <= attr || bgfx::AttribType::Count <= type
			|| 0 == num || 4 < num || 0 != (flags & ~3) || 0 != reserved
			|| offset < _layout.getStride() || offset >= stride
			|| _layout.has(bgfx::Attrib::Enum(attr) ) )
			{
				FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh vertex attribute is invalid.");
				return false;
			}

			bgfx::VertexLayout attribute;
			attribute.begin(bgfx::RendererType::Noop)
				.add(bgfx::Attrib::Enum(attr), num, bgfx::AttribType::Enum(type), 0 != (flags & 1), 0 != (flags & 2) )
				.end();

			if (attribute.getStride() > stride - offset)
			{
				FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh vertex attribute exceeds its stride.");
				return false;
			}

			meshSkipLayout(_layout, offset - _layout.getStride() );
			_layout.add(bgfx::Attrib::Enum(attr), num, bgfx::AttribType::Enum(type), 0 != (flags & 1), 0 != (flags & 2) );

			if (_layout.getStride() > stride)
			{
				FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh vertex attribute exceeds its stride.");
				return false;
			}
		}

		meshSkipLayout(_layout, stride - _layout.getStride() );
		_layout.end();

		// Match the packed inputs of vs_deferred_geom, as produced by meshc
		// with --packnormal 1 --tangent.
		if (!_layout.has(bgfx::Attrib::Position) || !_layout.has(bgfx::Attrib::Normal)
		|| !_layout.has(bgfx::Attrib::Tangent) || !_layout.has(bgfx::Attrib::TexCoord0) )
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Deferred meshes require positions, packed normals/tangents, and UVs.");
			return false;
		}

		uint8_t num;
		bgfx::AttribType::Enum type;
		bool normalized;
		bool asInt;
		_layout.decode(bgfx::Attrib::Position, num, type, normalized, asInt);

		if (3 != num || bgfx::AttribType::Float != type)
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh position must contain three floats.");
			return false;
		}

		const bgfx::Attrib::Enum packedAttributes[] = { bgfx::Attrib::Normal, bgfx::Attrib::Tangent };
		for (bgfx::Attrib::Enum attr : packedAttributes)
		{
			_layout.decode(attr, num, type, normalized, asInt);
			if (4 != num || bgfx::AttribType::Uint8 != type || !normalized || !asInt)
			{
				FROST_ERROR_SET(_err, kErrorMeshFormat, "Deferred meshes require meshc --packnormal 1 --tangent.");
				return false;
			}
		}

		_layout.decode(bgfx::Attrib::TexCoord0, num, type, normalized, asInt);

		if (2 != num || (bgfx::AttribType::Float != type && bgfx::AttribType::Half != type))
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh UVs must contain two floats or half floats.");
			return false;
		}

		return _err->isOk();
	}

	static const Memory* readMeshBuffer(MemoryReader& _reader, uint32_t _size, bool _compressed, bool _vertex, uint32_t _count, uint16_t _stride, Error* _err)
	{
		uint32_t storedSize = 0;
		readHE(&_reader, storedSize, true, _err);

		if (!_err->isOk() || 0 == storedSize || storedSize > _reader.remaining()
		|| (!_compressed && storedSize != _size) )
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh buffer size is invalid.");
			return NULL;
		}

		const Memory* mem = allocMemory(s_meshContext->allocator, _size);
		if (NULL == mem)
		{
			FROST_ERROR_SET(_err, kErrorMeshCreate, "Unable to allocate mesh upload memory.");
			return NULL;
		}

		if (_compressed)
		{
			const int result = _vertex
				? meshopt_decodeVertexBuffer(mem->data, _count, _stride, _reader.getDataPtr(), storedSize)
				: meshopt_decodeIndexBuffer(mem->data, _count, _stride, _reader.getDataPtr(), storedSize);

			if (0 != result)
			{
				release(mem);
				FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh buffer decompression failed.");
				return NULL;
			}
		}
		else
		{
			memCopy(mem->data, _reader.getDataPtr(), _size);
		}

		skip(&_reader, storedSize);
		return mem;
	}

#if FROST_CPU_ENDIAN_BIG
	static void swapMeshVertices(void* _data, uint32_t _count, const bgfx::VertexLayout& _layout)
	{
		for (uint32_t ii = 0; ii < bgfx::Attrib::Count; ++ii)
		{
			const bgfx::Attrib::Enum attr = bgfx::Attrib::Enum(ii);
			if (!_layout.has(attr) )
			{
				continue;
			}

			uint8_t num;
			bgfx::AttribType::Enum type;
			bool normalized;
			bool asInt;
			_layout.decode(attr, num, type, normalized, asInt);

			if (bgfx::AttribType::Int8 == type || bgfx::AttribType::Uint8 == type)
			{
				continue;
			}

			const uint32_t width = bgfx::AttribType::Int16 == type || bgfx::AttribType::Uint16 == type || bgfx::AttribType::Half == type ? 2 : 4;
			const uint32_t components = bgfx::AttribType::Uint10 == type ? 1 : num;

			for (uint32_t jj = 0; jj < _count; ++jj)
			{
				uint8_t* data = (uint8_t*)_data + jj * _layout.getStride() + _layout.getOffset(attr);
				for (uint32_t kk = 0; kk < components; ++kk, data += width)
				{
					if (2 == width)
					{
						uint16_t value;
						memCopy(&value, data, sizeof(value) );
						value = endianSwap(value);
						memCopy(data, &value, sizeof(value) );
					}
					else
					{
						uint32_t value;
						memCopy(&value, data, sizeof(value) );
						value = endianSwap(value);
						memCopy(data, &value, sizeof(value) );
					}
				}
			}
		}
	}
#endif // FROST_CPU_ENDIAN_BIG

	static bool readMeshSection(MemoryReader& _reader, MeshSection& _group, Error* _err)
	{
		if (!readMeshBounds(_reader, _group.bounds, _err) || !readMeshLayout(_reader, _group.layout, _err) )
		{
			return false;
		}

		uint32_t flags = 0;
		readHE(&_reader, _group.numVertices, true, _err);
		readHE(&_reader, _group.numIndices, true, _err);
		readHE(&_reader, flags, true, _err);

		const uint16_t stride = _group.layout.getStride();
		const uint16_t indexSize = 0 != (flags & MeshFormat::Index32) ? 4 : 2;

		if (!_err->isOk() || 0 == _group.numVertices || 0 == _group.numIndices || 0 != _group.numIndices % 3
		|| _group.numVertices > UINT32_MAX / stride || _group.numIndices > UINT32_MAX / indexSize
		|| (2 == indexSize && UINT16_MAX < _group.numVertices) || 0 != (flags & ~7)
		|| (0 != (flags & MeshFormat::VertexCompressed) && (0 != stride % 4 || 256 < stride) )
		|| (4 == indexSize && 0 == (bgfx::getCaps()->supported & BGFX_CAPS_INDEX32) ) )
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh group counts or encoding flags are invalid.");
			return false;
		}

		readHE(&_reader, _group.materialSlot, true, _err);
		const Memory* vertices = readMeshBuffer(_reader, _group.numVertices * stride,
			0 != (flags & MeshFormat::VertexCompressed), true, _group.numVertices, stride, _err);
		if (NULL == vertices)
		{
			return false;
		}

		const Memory* indices = readMeshBuffer(_reader, _group.numIndices * indexSize,
			0 != (flags & MeshFormat::IndexCompressed), false, _group.numIndices, indexSize, _err);
		if (NULL == indices)
		{
			release(vertices);
			return false;
		}

#if FROST_CPU_ENDIAN_BIG
		swapMeshVertices(vertices->data, _group.numVertices, _group.layout);
#endif // FROST_CPU_ENDIAN_BIG

		bool valid = true;
		for (uint32_t ii = 0; ii < _group.numIndices; ++ii)
		{
			uint32_t index = 0;
			uint8_t* data = (uint8_t*)indices->data + ii * indexSize;

			if (2 == indexSize)
			{
				uint16_t value;
				memCopy(&value, data, sizeof(value) );
				value = 0 != (flags & MeshFormat::IndexCompressed) ? value : toHostEndian(value, true);
				index = value;
				memCopy(data, &value, sizeof(value) );
			}
			else
			{
				memCopy(&index, data, sizeof(index) );
				index = 0 != (flags & MeshFormat::IndexCompressed) ? index : toHostEndian(index, true);
				memCopy(data, &index, sizeof(index) );
			}

			valid &= index < _group.numVertices;
		}
		for (uint32_t ii = 0; ii < _group.numVertices; ++ii)
		{
			float position[4];
			float normal[4];
			float tangent[4];
			float uv[4];
			bgfx::vertexUnpack(position, bgfx::Attrib::Position, _group.layout, vertices->data, ii);
			bgfx::vertexUnpack(normal, bgfx::Attrib::Normal, _group.layout, vertices->data, ii);
			bgfx::vertexUnpack(tangent, bgfx::Attrib::Tangent, _group.layout, vertices->data, ii);
			bgfx::vertexUnpack(uv, bgfx::Attrib::TexCoord0, _group.layout, vertices->data, ii);
			valid &= isFinite(position[0]) && isFinite(position[1]) && isFinite(position[2])
				&& isFinite(normal[0]) && isFinite(normal[1]) && isFinite(normal[2])
				&& isFinite(tangent[0]) && isFinite(tangent[1]) && isFinite(tangent[2]) && isFinite(tangent[3])
				&& isFinite(uv[0]) && isFinite(uv[1])
				&& 0.5f < normal[0]*normal[0] + normal[1]*normal[1] + normal[2]*normal[2]
				&& 0.5f < tangent[0]*tangent[0] + tangent[1]*tangent[1] + tangent[2]*tangent[2]
				&& 0.5f < abs(tangent[3]);
		}

		if (!valid || !_err->isOk() )
		{
			release(vertices);
			release(indices);
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh indices or vertices are invalid.");
			return false;
		}

		_group.vertices = vertices;
		_group.indices = indices;

		return true;
	}

	static bool readMeshBvh(MemoryReader& _reader, MeshBvh& _mesh, Error* _err)
	{
		uint32_t nodes = 0, primitives = 0;
		readHE(&_reader, nodes, true, _err);
		readHE(&_reader, primitives, true, _err);
		if (!_err->isOk() || primitives != _mesh.triangles.size() || 0 == nodes ||
			nodes > uint64_t(primitives) * 2 ||
			uint64_t(nodes) * 32 + uint64_t(primitives) * 4 != _reader.remaining())
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh BVH counts are invalid.");
			return false;
		}
		_mesh.tree.nodes.resize(nodes);
		_mesh.tree.masks.resize(nodes, UINT32_MAX);
		for (BvhNode& node : _mesh.tree.nodes)
		{
			if (!readMeshBounds(_reader, node.bounds, _err)) { return false; }
			readHE(&_reader, node.first, true, _err);
			readHE(&_reader, node.count, true, _err);
		}
		std::vector<uint8_t> used(primitives, 0), ranges(primitives, 0), parents(nodes, 0),
			depths(nodes, 0);
		for (uint32_t ii = 0; ii < primitives; ++ii)
		{
			uint32_t id = 0;
			readHE(&_reader, id, true, _err);
			if (id >= primitives || used[id]++)
			{
				FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh BVH primitive is invalid.");
				return false;
			}
			_mesh.tree.primitives[ii] = { triangleBounds(_mesh, id), id };
		}
		const auto contains = [](const Aabb& _outer, const Aabb& _inner)
		{
			return _outer.min.x <= _inner.min.x && _outer.min.y <= _inner.min.y &&
				_outer.min.z <= _inner.min.z && _outer.max.x >= _inner.max.x &&
				_outer.max.y >= _inner.max.y && _outer.max.z >= _inner.max.z;
		};
		bool valid = true;
		for (uint32_t ii = 0; ii < nodes && valid; ++ii)
		{
			const BvhNode& node = _mesh.tree.nodes[ii];
			valid &= 0 == ii || parents[ii] == 1;
			if (0 == node.count)
			{
				valid &= node.first > ii && uint64_t(node.first) + 1 < nodes && depths[ii] < 48;
				if (!valid) { break; }
				for (uint32_t child = node.first; child < node.first + 2; ++child)
				{
					valid &= 0 == parents[child]++ &&
						contains(node.bounds, _mesh.tree.nodes[child].bounds);
					depths[child] = depths[ii] + 1;
				}
			}
			else {
				valid &= uint64_t(node.first) + node.count <= primitives;
				if (!valid) { break; }
				for (uint32_t jj = node.first; jj < node.first + node.count; ++jj)
				{
					valid &= 0 == ranges[jj]++ &&
						contains(node.bounds, _mesh.tree.primitives[jj].bounds);
				}
			}
		}
		for (uint8_t range : ranges) { valid &= range == 1; }
		if (!valid || !_err->isOk())
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh BVH topology or bounds are invalid.");
			return false;
		}
		return true;
	}

	static MeshHandle meshCreate(const Memory* _mem, const MaterialHandle* _materials, uint16_t _numMaterials, Error* _err)
	{
		MeshHandle handle;
		if (!_err->isOk())
		{
			return handle;
		}

		if (NULL == s_meshContext)
		{
			FROST_ERROR_SET(_err, kErrorMeshCreate, "Mesh creation requires graphics startup.");
			return handle;
		}

		AssetHeader header;
		if (!readAssetHeader(_mem, &header, _err) )
		{
			return handle;
		}
		if (kAssetTypeMesh != header.type ||
			(header.payloadVersion < 4 || header.payloadVersion > kMeshVersion) ||
			header.dependencyCount != _numMaterials || (0 != _numMaterials && NULL == _materials))
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh asset type, version, or dependencies are unsupported.");
			return handle;
		}

		MemoryReader reader((const uint8_t*)_mem->data + header.payloadOffset, header.payloadSize);

		MeshRef mesh;
		MeshBvh rays;
		mesh.guid = header.guid;

		readHE(&reader, mesh.numLods, true, _err);
		if (!_err->isOk() || 0 == mesh.numLods || mesh.numLods > reader.remaining() / 54)
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh LOD count is invalid.");
			return handle;
		}

		for (uint16_t ii = 0; ii < _numMaterials; ++ii)
		{
			AssetDependency dependency;
			if (!readAssetDependency(_mem, ii, &dependency, _err)) { return handle; }
			const MaterialRef* material = getMaterialRef(_materials[ii]);
			if (kAssetTypeMaterial != dependency.type || NULL == material || material->guid != dependency.guid)
			{
				FROST_ERROR_SET(_err, kErrorMeshFormat, "Resolved mesh material does not match its dependency GUID.");
				return handle;
			}
		}
		uint16_t numSlots = 0;
		readHE(&reader, numSlots, true, _err);
		if (!_err->isOk() || 0 == numSlots || numSlots > reader.remaining() / 6)
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh material slot count is invalid.");
			return handle;
		}
		mesh.materials = (MeshMaterialBinding*)alloc(s_meshContext->allocator, sizeof(MeshMaterialBinding) * numSlots);
		mesh.materialNames = (char**)alloc(s_meshContext->allocator, sizeof(char*) * numSlots);
		if (NULL == mesh.materials)
		{
			FROST_ERROR_SET(_err, kErrorMeshCreate, "Unable to allocate mesh material slots.");
			return handle;
		}
		for (uint16_t ii = 0; ii < numSlots; ++ii) { mesh.materials[ii] = meshMaterialBinding({}); mesh.materialNames[ii] = NULL; }
		mesh.numMaterials = numSlots;
		for (uint16_t ii = 0; ii < numSlots && _err->isOk(); ++ii)
		{
			mesh.materialNames[ii] = readMeshString(reader, _err);
			uint32_t index = UINT32_MAX;
			readHE(&reader, index, true, _err);
			if (!_err->isOk()) { break; }
			if (UINT32_MAX != index)
			{
				if (index >= _numMaterials)
				{
					FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh material dependency index is invalid.");
					break;
				}
				mesh.materials[ii] = meshMaterialBinding(_materials[index]);
				addRef(mesh.materials[ii].handle);
			}
			for (uint16_t jj = 0; jj < ii; ++jj)
			{
				if (0 == strCmp(mesh.materialNames[ii], mesh.materialNames[jj]))
				{
					FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh contains duplicate material slot names.");
					break;
				}
			}
		}
		if (!_err->isOk()) { destroyMesh(mesh); return handle; }

		// Hash authored payload at load time; retain decoded geometry only.
		uint64_t geometryHash[2];
		for (uint8_t ii = 0; ii < 2; ++ii)
		{
			HashMurmur3_64 hash; hash.begin(ii);
			hash.add((const uint8_t*)_mem->data + header.payloadOffset, header.payloadSize);
			geometryHash[ii] = hash.end();
		}
		for (MeshGeometry* geometry = s_meshContext->geometries[geometryHash[0] & 255]; NULL != geometry; geometry = geometry->next)
		{
			if (geometryHash[0] == geometry->hash[0] && geometryHash[1] == geometry->hash[1])
			{
				for (uint16_t ii = 0; ii < numSlots; ++ii) { free(s_meshContext->allocator, mesh.materialNames[ii]); }
				free(s_meshContext->allocator, mesh.materialNames);
				mesh.materialNames = geometry->materialNames;
				mesh.geometry = geometry; mesh.lods = geometry->lods; ++geometry->refCount;
				reader.seek(reader.remaining(), Whence::Current); break;
			}
		}

		MeshSkinView skin;
		if (NULL == mesh.geometry && header.payloadVersion == 6
			&& !readSkinPalette(reader, skin, s_meshContext->allocator, _err))
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Invalid mesh skin palette.");
			destroyMesh(mesh);
			return handle;
		}
		if (NULL == mesh.geometry)
		{
			mesh.lods = (MeshLod*)alloc(s_meshContext->allocator, sizeof(MeshLod) * mesh.numLods);
			if (NULL == mesh.lods)
			{
				free(s_meshContext->allocator, const_cast<MeshSkinBinding*>(skin.bindings));
				destroyMesh(mesh);
				FROST_ERROR_SET(_err, kErrorMeshCreate, "Unable to allocate mesh LODs.");
				return handle;
			}
			for (uint16_t ii = 0; ii < mesh.numLods; ++ii)
			{
				FROST_PLACEMENT_NEW(&mesh.lods[ii], MeshLod)();
			}
			uint32_t boundsOffset = 0;
			for (uint16_t lodIndex = 0; lodIndex < mesh.numLods && _err->isOk(); ++lodIndex)
			{
				MeshLod& lod = mesh.lods[lodIndex];
				readHE(&reader, lod.numSections, true, _err);
				if (!_err->isOk() || 0 == lod.numSections || UINT16_MAX < lod.numSections || lod.numSections > reader.remaining() / 54)
				{
					FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh LOD group count is invalid.");
					break;
				}
				lod.boundsOffset = boundsOffset; boundsOffset += lod.numSections;
				lod.sections = (MeshSection*)alloc(s_meshContext->allocator, sizeof(MeshSection) * lod.numSections);
				if (NULL == lod.sections)
				{
					FROST_ERROR_SET(_err, kErrorMeshCreate, "Unable to allocate mesh sections.");
					break;
				}
				for (uint32_t ii = 0; ii < lod.numSections; ++ii)
				{
					FROST_PLACEMENT_NEW(&lod.sections[ii], MeshSection)();
				}
				for (uint32_t ii = 0; ii < lod.numSections && _err->isOk(); ++ii)
				{
					MeshSection& group = lod.sections[ii];
					if (!readMeshSection(reader, group, _err)) { break; }
					if (!validSkinVertices(group.layout, group.vertices->data, group.numVertices, skin.count))
					{
						FROST_ERROR_SET(_err, kErrorMeshFormat, "Invalid vertex skin influences.");
						break;
					}
					if (group.materialSlot >= mesh.numMaterials)
					{
						FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh group material slot is invalid.");
					}
				}
			}

		}

		if (_err->isOk() && NULL == mesh.geometry)
		{
			const MeshLod& lod = mesh.lods[0];
			for (uint32_t ii = 0; ii < lod.numSections; ++ii)
			{
				const MeshSection& section = lod.sections[ii];
				appendMeshBvh(rays, section.vertices->data, section.numVertices, section.layout,
					section.indices->data, section.numIndices,
					uint8_t(section.indices->size / section.numIndices), ii);
			}
			if (header.payloadVersion == 4) { buildBvh(rays.tree); }
			else {
				readMeshBvh(reader, rays, _err);
			}
		}
		if (_err->isOk() && 0 != reader.remaining() )
		{
			FROST_ERROR_SET(_err, kErrorMeshFormat, "Mesh payload contains trailing data.");
		}

		if (_err->isOk() )
		{
			handle.idx = s_meshContext->handles->alloc();
			if (!isValid(handle) )
			{
				FROST_ERROR_SET(_err, kErrorMeshCreate, "Mesh handle capacity has been reached.");
			}
		}

		if (!_err->isOk() )
		{
			free(s_meshContext->allocator, const_cast<MeshSkinBinding*>(skin.bindings));
			destroyMesh(mesh);
			return handle;
		}

		if (NULL == mesh.geometry)
		{
			MeshGeometry* geometry = (MeshGeometry*)alloc(s_meshContext->allocator, sizeof(MeshGeometry));
			FROST_PLACEMENT_NEW(geometry, MeshGeometry)();
			geometry->skin = skin;
			geometry->rays = std::move(rays);
			geometry->materialNames = mesh.materialNames;
			uploadMeshLods(mesh.lods, mesh.numLods);
			geometry->lods = mesh.lods;
			geometry->bounds = mesh.lods[0].sections[0].bounds;
			for (uint16_t lod = 0; lod < mesh.numLods; ++lod)
			{
				for (uint32_t ii = 0; ii < mesh.lods[lod].numSections; ++ii)
				{
					geometry->bounds.min = min(geometry->bounds.min, mesh.lods[lod].sections[ii].bounds.min);
					geometry->bounds.max = max(geometry->bounds.max, mesh.lods[lod].sections[ii].bounds.max);
				}
			}
			++s_meshContext->numGeometries;
			s_meshContext->bvhBytes += meshBvhBytes(geometry->rays);
			memCopy(geometry->hash, geometryHash, sizeof(geometryHash));
			geometry->refCount = 1;
			geometry->numLods = mesh.numLods;
			geometry->numMaterials = mesh.numMaterials;
			geometry->next = s_meshContext->geometries[geometryHash[0] & 255];
			s_meshContext->geometries[geometryHash[0] & 255] = geometry;
			mesh.geometry = geometry;
		}
		mesh.refCount = 1;
		mesh.revision = ++s_meshContext->revision;
		s_meshContext->refs[handle.idx] = mesh;
		return handle;
	}

	MeshHandle createMesh(const Memory* _mem, Error* _err)
	{
		FROST_PROFILER_SCOPE("createMesh", 0xff66aadd);
		FROST_ERROR_SCOPE(_err);
		const MeshHandle handle = meshCreate(_mem, NULL, 0, _err);
		release(_mem);
		return handle;
	}

	MeshHandle createMesh(const Memory* _mem, const MaterialHandle* _materials, uint16_t _numMaterials, Error* _err)
	{
		FROST_PROFILER_SCOPE("createMesh", 0xff66aadd);
		FROST_ERROR_SCOPE(_err);
		const MeshHandle handle = meshCreate(_mem, _materials, _numMaterials, _err);
		release(_mem);
		return handle;
	}


} // namespace frost
#endif // FROST_GRAPHICS_LOADER_H
