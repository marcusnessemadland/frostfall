#ifndef FROST_SCENE_VALIDATION_H
#define FROST_SCENE_VALIDATION_H
#include <scene/scene.h>
#include <frost/readerwriter.h>
#include <string>
#include <unordered_set>

namespace frost
{
	// Validate record boundaries without resolving assets or requiring game component types.
	inline bool validateSceneAsset(const Memory* memory, Error* error)
	{
		AssetHeader header;
		if (!readAssetHeader(memory, &header, error)) return false;
		if (header.type != kAssetTypeScene || (header.payloadVersion != kSceneVersion && header.payloadVersion != kSceneLegacyVersion)) return false;
		MemoryReader reader(static_cast<const uint8_t*>(memory->data) + header.payloadOffset, header.payloadSize);
		auto text = [&](MemoryReader& input, bool wide, std::string* result) {
			uint32_t length = 0;
			if (wide) readHE(&input, length, true, error);
			else { uint16_t size = 0; readHE(&input, size, true, error); length = size; }
			if (!error->isOk() || length > uint64_t(input.remaining()) || length > 16 * 1024 * 1024) return false;
			const auto* data = input.getDataPtr();
			for (uint32_t i = 0; i < length; ++i) if (!data[i]) return false;
			if (result) result->assign(reinterpret_cast<const char*>(data), length);
			input.seek(length, Whence::Current);
			return true;
		};
		uint32_t entities = 0;
		readHE(&reader, entities, true, error);
		if (!error->isOk() || entities > header.payloadSize / 8) return false;
		std::unordered_set<std::string> names;
		for (uint32_t entity = 0; entity < entities; ++entity)
		{
			uint32_t parent = UINT32_MAX;
			readHE(&reader, parent, true, error);
			std::string name;
			if ((parent != UINT32_MAX && (parent >= entities || parent == entity)) || !text(reader, false, &name) || name.empty() || !names.insert(name).second) return false;
			uint16_t components = 0;
			readHE(&reader, components, true, error);
			for (uint16_t i = 0; i < components; ++i)
			{
				uint32_t id = 0, size = 0;
				readHE(&reader, id, true, error); readHE(&reader, size, true, error);
				if (!error->isOk() || size > uint64_t(reader.remaining())) return false;
				MemoryReader component(reader.getDataPtr(), size);
				reader.seek(size, Whence::Current);
				if (id == kSceneReflectedComponent)
				{
					std::string type;
					if (!text(component, false, &type) || type.empty()) return false;
					uint16_t fields = 0; readHE(&component, fields, true, error);
					std::unordered_set<std::string> fieldNames;
					for (uint16_t f = 0; f < fields; ++f)
					{
						std::string field;
						if (!text(component, false, &field) || field.empty() || !fieldNames.insert(field).second || !text(component, true, nullptr)) return false;
						uint32_t dependency = UINT32_MAX; readHE(&component, dependency, true, error);
						if (dependency != UINT32_MAX && dependency >= header.dependencyCount) return false;
					}
				}
				else
				{
					const auto* schema = getSceneComponentSchema(id);
					if (!schema) return false;
					for (uint32_t f = 0; f < schema->numFields; ++f)
					{
						const auto& field = schema->fields[f];
						uint32_t bytes = field.count * (field.type == SceneField::Bool ? 1 : 4);
						if (field.type == SceneField::Materials) { uint16_t count = 0; readHE(&component, count, true, error); bytes = uint32_t(count) * 4; }
						if (!error->isOk() || bytes > uint64_t(component.remaining())) return false;
						component.seek(bytes, Whence::Current);
					}
				}
				if (!error->isOk() || component.remaining() != 0) return false;
			}
		}
		return error->isOk() && reader.remaining() == 0;
	}
}
#endif
