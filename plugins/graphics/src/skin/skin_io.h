/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_GRAPHICS_SKIN_IO_H_HEADER_GUARD
#define FROST_GRAPHICS_SKIN_IO_H_HEADER_GUARD

#include <mesh/skin.h>
#include <frost/readerwriter.h>
#include <frost/allocator.h>
#include <math.h>
#include <string.h>
#include <bgfx/bgfx.h>

namespace frost
{
	inline bool readSkinMatrix(MemoryReader& _reader, float (&_matrix)[16], Error* _err)
	{
		for (float& value : _matrix)
		{
			uint32_t bits;
			if (4 != readHE(&_reader, bits, true, _err)) { return false; }
			memcpy(&value, &bits, 4);
			if (!isfinite(value)) { return false; }
		}
		return true;
	}

	inline bool readSkinPalette(MemoryReader& _reader, MeshSkinView& _view
		, AllocatorI* _allocator, Error* _err)
	{
		uint16_t count = 0;
		if (2 != readHE(&_reader, count, true, _err) || !count
			|| !readSkinMatrix(_reader, _view.sourceToMesh, _err)
			|| count > _reader.remaining() / 67) { return false; }

		MeshSkinBinding* bindings = static_cast<MeshSkinBinding*>(alloc(_allocator, count * sizeof(MeshSkinBinding)));
		if (NULL == bindings) { return false; }
		for (uint16_t i = 0; i < count; ++i)
		{
			uint16_t length = 0;
			if (2 != readHE(&_reader, length, true, _err) || !length || length >= sizeof(bindings[i].name)
				|| length != _reader.read(bindings[i].name, length, _err)
				|| NULL != memchr(bindings[i].name, 0, length)
				|| !readSkinMatrix(_reader, bindings[i].inverseBind, _err))
			{
				free(_allocator, bindings);
				return false;
			}
			bindings[i].name[length] = 0;
		}
		_view.bindings = bindings;
		_view.count = count;
		return true;
	}

	inline bool validSkinVertices(const bgfx::VertexLayout& _layout, const void* _data
		, uint32_t _vertices, uint16_t _bindings)
	{
		if (!_bindings) { return true; }
		uint16_t offsets[2];
		const bgfx::Attrib::Enum attributes[] = { bgfx::Attrib::Indices, bgfx::Attrib::Weight };
		for (uint32_t i = 0; i < 2; ++i)
		{
			uint8_t count;
			bgfx::AttribType::Enum type;
			bool normalized, asInt;
			if (!_layout.has(attributes[i])) { return false; }
			_layout.decode(attributes[i], count, type, normalized, asInt);
			offsets[i] = _layout.getOffset(attributes[i]);
			if (count != 4 || normalized || type != (i ? bgfx::AttribType::Float : bgfx::AttribType::Uint16)
				|| offsets[i] + (i ? 16 : 8) > _layout.getStride()) { return false; }
		}
		const uint8_t* vertex = static_cast<const uint8_t*>(_data);
		for (uint32_t i = 0; i < _vertices; ++i, vertex += _layout.getStride())
		{
			uint16_t joints[4];
			float weights[4];
			memcpy(joints, vertex + offsets[0], sizeof(joints));
			memcpy(weights, vertex + offsets[1], sizeof(weights));
			float sum = 0;
			for (uint32_t lane = 0; lane < 4; ++lane)
			{
				if (joints[lane] >= _bindings || !isfinite(weights[lane]) || weights[lane] < 0) { return false; }
				sum += weights[lane];
			}
			// Zero marks a rigid primitive in a mesh that also has skinned sections.
			if (sum != 0 && fabsf(sum - 1) > 0.001f) { return false; }
		}
		return true;
	}
}
#endif // FROST_GRAPHICS_SKIN_IO_H_HEADER_GUARD
