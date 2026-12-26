/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_ANIMATION_ARCHIVE_H_HEADER_GUARD
#define FROST_PLUGIN_ANIMATION_ARCHIVE_H_HEADER_GUARD

#include <animation/animation.h>
#include <ozz/animation/runtime/animation.h>
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/base/io/archive.h>
#include <ozz/base/io/stream.h>
#include <math.h>
#include <string.h>

namespace frost
{
	// ozz assumes trusted archives. Check the pinned little-endian layout before
	// letting its deserializer use counts for allocations, reads and name fixups.
	inline uint32_t archiveWord(const uint8_t* _data)
	{
		return uint32_t(_data[0]) | uint32_t(_data[1]) << 8
			| uint32_t(_data[2]) << 16 | uint32_t(_data[3]) << 24;
	}

	inline float archiveFloat(const uint8_t* _data)
	{
		float value;
		uint32_t bits = archiveWord(_data);
		memcpy(&value, &bits, sizeof(value));
		return value;
	}

	inline bool validArchiveBody(const uint8_t* _data, uint32_t _size
		, const ozz::animation::Skeleton&)
	{
		if (_size < 12 || archiveWord(_data) != 2) { return false; }
		uint32_t joints = archiveWord(_data + 4);
		uint32_t chars = archiveWord(_data + 8);
		if (!joints || joints > ozz::animation::Skeleton::kMaxJoints
			|| 12ull + chars + joints * 2 + ((joints + 3) / 4) * 160 != _size)
		{
			return false;
		}

		const uint8_t* names = _data + 12;
		const uint8_t* parents = names + chars;
		for (uint32_t i = 0; i < joints; ++i)
		{
			const uint8_t* end = static_cast<const uint8_t*>(memchr(names, 0, parents - names));
			uint16_t parent = parents[i * 2] | (parents[i * 2 + 1] << 8);
			if (NULL == end || end == names || (parent != UINT16_MAX && parent >= i))
			{
				return false;
			}
			names = end + 1;
		}
		const uint8_t* poses = parents + joints * 2;
		for (const uint8_t* p = poses; p < _data + _size; p += 4)
		{
			if (!isfinite(archiveFloat(p))) { return false; }
		}
		return names == parents;
	}

	inline bool validArchiveBody(const uint8_t* _data, uint32_t _size
		, const ozz::animation::Animation&)
	{
		if (_size < 56 || archiveWord(_data) != 7) { return false; }
		float duration = archiveFloat(_data + 4);
		uint32_t tracks = archiveWord(_data + 8);
		uint32_t name = archiveWord(_data + 12);
		uint32_t times = archiveWord(_data + 16);
		if (!isfinite(duration) || duration <= 0 || !tracks
			|| tracks > ozz::animation::Skeleton::kMaxJoints || times < 2 || times > UINT16_MAX)
		{
			return false;
		}

		uint64_t size = 56ull + name + times * 4;
		for (uint32_t i = 0; i < 3; ++i)
		{
			uint32_t keys = archiveWord(_data + 20 + i * 4);
			uint32_t entries = archiveWord(_data + 32 + i * 8);
			uint32_t offsets = archiveWord(_data + 36 + i * 8);
			if (keys < ((tracks + 3) / 4) * 8 || entries || offsets) { return false; }
			size += uint64_t(keys) * (times > 255 ? 10 : 9) + 4;
		}
		if (size != _size) { return false; }
		const uint8_t* cursor = _data + 56 + name;
		float previous = -1.f;
		for (uint32_t i = 0; i < times; ++i, cursor += 4)
		{
			float time = archiveFloat(cursor);
			if (!isfinite(time) || time <= previous || time < 0 || time > 1) { return false; }
			previous = time;
		}
		if (archiveFloat(cursor - times * 4) != 0 || previous != 1) { return false; }

		// The sampler follows back-references to the current right key of a track.
		// Each key can be superseded only once. Distances are 16-bit, so a rolling
		// bitset covers every possible predecessor without allocating per key.
		uint32_t lanes = (tracks + 3) & ~3u;
		for (uint32_t i = 0; i < 3; ++i)
		{
			uint32_t keys = archiveWord(_data + 20 + i * 4);
			uint32_t width = times > 255 ? 2 : 1;
			const uint8_t* distances = cursor + keys * width;
			const auto ratio = [&](uint32_t _key) -> uint32_t
			{
				const uint8_t* p = cursor + _key * width;
				return width == 1 ? p[0] : p[0] | (uint32_t(p[1]) << 8);
			};
			uint32_t live[2048] = {};
			uint32_t lastStart = 0;
			for (uint32_t key = 0; key < keys; ++key)
			{
				uint32_t distance = distances[key * 2] | (uint32_t(distances[key * 2 + 1]) << 8);
				uint32_t end = ratio(key);
				if (end >= times) { return false; }
				if (key < lanes)
				{
					if (end || distance) { return false; }
				}
				else
				{
					if (!distance || distance > key || (key < lanes * 2 && distance != lanes)) { return false; }
					uint32_t parent = key - distance;
					uint32_t start = ratio(parent);
					uint32_t mask = 1u << (parent & 31);
					uint32_t& active = live[(parent >> 5) & 2047];
					if (!(active & mask) || start >= end || start < lastStart) { return false; }
					active &= ~mask;
					lastStart = start;
				}
				uint32_t mask = 1u << (key & 31);
				uint32_t& active = live[(key >> 5) & 2047];
				if (active & mask) { return false; }
				if (end + 1 != times) { active |= mask; }
			}
			for (uint32_t bits : live) { if (bits) { return false; } }
			cursor = distances + keys * 2 + 4 + keys * 6;
		}
		return true;
	}

	template<typename T>
	bool readAnimationArchive(const Memory* _memory, const AssetHeader& _header, T& _object)
	{
		const char* tag = ozz::io::internal::Tag<const T>::Get();
		uint32_t prefix = uint32_t(strlen(tag)) + 2;
		const uint8_t* bytes = static_cast<const uint8_t*>(_memory->data) + _header.payloadOffset;
		uint32_t size = _header.payloadSize;
		if (size < prefix || size > INT32_MAX || bytes[0] != ozz::kLittleEndian
			|| memcmp(bytes + 1, tag, prefix - 1)
			|| !validArchiveBody(bytes + prefix, size - prefix, _object))
		{
			return false;
		}

		ozz::io::MemoryStream stream;
		if (stream.Write(bytes, size) != size || stream.Seek(0, stream.kSet)) { return false; }
		ozz::io::IArchive archive(&stream);
		archive >> _object;
		return stream.Tell() == int32_t(size);
	}
}
#endif // FROST_PLUGIN_ANIMATION_ARCHIVE_H_HEADER_GUARD
