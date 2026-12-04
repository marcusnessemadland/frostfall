/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include <scene/scene.h>
#include <graphics/graphics.h>
#include <frost/commandline.h>
#include <frost/file.h>
#include <frost/scanner.h>
#include <frost/settings.h>
#include <frost/hash.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <cstdio>

using namespace frost;

static std::vector<std::string> words(StringView _text)
{
	std::vector<std::string> result;
	Scanner scanner(_text);
	while (!scanner.isDone())
	{
		scanner.accept(Scanner::Class::Space);
		const StringView word = scanner.accept(Scanner::Class::NonSpace);
		if (!word.isEmpty()) { result.emplace_back(word.getPtr(), word.getLength()); }
	}
	return result;
}

static uint32_t entityIndex(const std::vector<std::string>& _entities, StringView _name)
{
	for (uint32_t ii = 0; ii < _entities.size(); ++ii)
	{
		if (0 == strCmp(_entities[ii].c_str(), _name)) { return ii; }
	}
	return UINT32_MAX;
}

static bool writeReference(WriterI& _writer, StringView _text, uint32_t _type,
	std::vector<AssetDependency>& _dependencies, Error& _err, bool _optional)
{
	uint32_t index = UINT32_MAX;
	if (!_text.isEmpty() && 0 != strCmp(_text, "none"))
	{
		Guid guid;
		if (!fromString(&guid, _text) || !isValid(guid)) { return false; }
		for (index = 0; index < _dependencies.size(); ++index)
		{
			if (_dependencies[index].guid == guid && _dependencies[index].type == _type) { break; }
		}
		if (index == _dependencies.size()) { _dependencies.push_back({ guid, _type }); }
	}
	else if (!_optional) { return false; }
	writeLE(&_writer, index, &_err);
	return _err.isOk();
}

static std::string stringValue(StringView text)
{
	if (text.isEmpty()) return {};
	return {text.getPtr(), size_t(text.getLength())};
}
static bool writeText(WriterI& writer, const std::string& text, bool wide, Error& error)
{
	if ((!wide && text.size() > UINT16_MAX) || text.size() > INT32_MAX) return false;
	if (wide) writeLE(&writer, uint32_t(text.size()), &error);
	else writeLE(&writer, uint16_t(text.size()), &error);
	write(&writer, text.data(), int32_t(text.size()), &error);
	return error.isOk();
}
// Cook authored material overrides into ordinary mesh assets. Runtime Scene stays generic.
static std::string meshVariant(const std::filesystem::path& _runtime,
	const std::string& _source, const std::string& _materials, Error& _err)
{
	namespace fs = std::filesystem;
	static std::unordered_map<std::string, fs::path> meshes;
	static std::unordered_map<std::string, std::string> variants;
	const std::string key = _source + ":" + _materials;
	if (auto it = variants.find(key); it != variants.end()) { return it->second; }
	if (meshes.empty() && fs::exists(_runtime))
	{
		for (const auto& file : fs::recursive_directory_iterator(_runtime))
		{
			if (!file.is_regular_file() || file.path().extension() != ".bin") { continue; }
			std::ifstream input(file.path(), std::ios::binary);
			uint8_t prefix[32];
			if (!input.read(reinterpret_cast<char*>(prefix), sizeof(prefix))) { continue; }
			MemoryReader reader(prefix, sizeof(prefix));
			uint32_t magic, type;
			readHE(&reader, magic, true, ErrorIgnore{}); reader.seek(4, Whence::Current);
			readHE(&reader, type, true, ErrorIgnore{}); reader.seek(4, Whence::Current);
			Guid guid; read(&reader, guid.data, sizeof(guid.data), ErrorIgnore{});
			if (magic != kAssetMagic || type != kAssetTypeMesh) { continue; }
			char name[37]; toString(name, sizeof(name), guid);
			meshes.emplace(name, file.path());
		}
	}
	Guid sourceGuid;
	if (!fromString(&sourceGuid, _source.c_str()) || !isValid(sourceGuid)) { return {}; }
	char sourceName[37]; toString(sourceName, sizeof(sourceName), sourceGuid);
	const auto source = meshes.find(sourceName);
	if (source == meshes.end())
	{
		frost::printf("Compile mesh %s before its scene; use --runtime to locate it.\n",
			_source.c_str());
		return {};
	}
	std::ifstream input(source->second, std::ios::binary | std::ios::ate);
	const auto size = input.tellg();
	if (size < 0 || uint64_t(size) > INT32_MAX) { return {}; }
	std::vector<uint8_t> bytes(static_cast<size_t>(size));
	input.seekg(0);
	if (!input.read(reinterpret_cast<char*>(bytes.data()), size)) { return {}; }
	Memory memory{ bytes.data(), uint32_t(bytes.size()) };
	AssetHeader header;
	if (!readAssetHeader(&memory, &header, &_err) || header.type != kAssetTypeMesh
		|| (header.payloadVersion != 4 && header.payloadVersion != kMeshVersion)) { return {}; }
	MemoryReader reader(bytes.data() + header.payloadOffset, header.payloadSize);
	reader.seek(2, Whence::Current); // LOD count precedes material slots.
	uint16_t slots = 0; readHE(&reader, slots, true, &_err);
	const auto overrides = words(_materials.c_str());
	if (!_err.isOk() || overrides.size() > slots) { return {}; }
	std::vector<AssetDependency> dependencies;
	std::vector<uint8_t> payload(bytes.begin() + header.payloadOffset,
		bytes.begin() + header.payloadOffset + header.payloadSize);
	for (uint16_t ii = 0; ii < slots; ++ii)
	{
		uint16_t length = 0; readHE(&reader, length, true, &_err);
		if (!_err.isOk() || length > reader.remaining()) { return {}; }
		reader.seek(length, Whence::Current);
		const uint32_t offset = uint32_t(reader.getPos());
		uint32_t index = UINT32_MAX; readHE(&reader, index, true, &_err);
		if (!_err.isOk()) { return {}; }
		AssetDependency dependency; dependency.type = kAssetTypeMaterial;
		if (index != UINT32_MAX && (!readAssetDependency(&memory, index, &dependency, &_err)
			|| dependency.type != kAssetTypeMaterial)) { return {}; }
		if (ii < overrides.size() && overrides[ii] != "none"
			&& (!fromString(&dependency.guid, overrides[ii].c_str())
				|| !isValid(dependency.guid))) { return {}; }
		index = UINT32_MAX;
		if (isValid(dependency.guid))
		{
			for (index = 0; index < dependencies.size(); ++index)
				if (dependencies[index].guid == dependency.guid) { break; }
			if (index == dependencies.size()) { dependencies.push_back(dependency); }
		}
		StaticMemoryBlockWriter writer(payload.data() + offset, sizeof(index));
		writeLE(&writer, index, &_err);
	}
	// Include source contents: a failed scene cook cannot replace an older scene's variants.
	for (uint32_t ii = 0; ii < 2; ++ii)
	{
		HashMurmur3_64 hash; hash.begin(ii);
		hash.add(bytes.data(), int32_t(bytes.size())); hash.add(_materials.c_str());
		const uint64_t value = hash.end();
		for (uint32_t jj = 0; jj < 8; ++jj) { header.guid.data[ii * 8 + jj] = uint8_t(value >> (jj * 8)); }
	}
	header.dependencyOffset = kAssetHeaderSize;
	header.dependencyCount = uint32_t(dependencies.size());
	header.payloadOffset = kAssetHeaderSize + header.dependencyCount * kAssetDependencySize;
	std::vector<uint8_t> cooked(size_t(header.payloadOffset) + header.payloadSize);
	writeAssetHeader(cooked.data(), uint32_t(cooked.size()), header, &_err);
	for (uint32_t ii = 0; ii < dependencies.size(); ++ii)
		writeAssetDependency(cooked.data() + kAssetHeaderSize + ii * kAssetDependencySize,
			kAssetDependencySize, dependencies[ii], &_err);
	memCopy(cooked.data() + header.payloadOffset, payload.data(), payload.size());
	char guid[37]; toString(guid, sizeof(guid), header.guid);
	const fs::path directory = _runtime / "scene-variants";
	fs::create_directories(directory);
	const fs::path output = directory / (std::string(guid) + ".bin");
	if (!fs::exists(output))
	{
		fs::path temporary = output; temporary += ".tmp";
		std::ofstream file(temporary, std::ios::binary);
		file.write(reinterpret_cast<const char*>(cooked.data()), cooked.size());
		file.close();
		if (!file || !_err.isOk()) { return {}; }
		fs::rename(temporary, output);
	}
	return variants[key] = guid;
}

static bool writeComponent(WriterI& output, const std::string& component,
	const std::string& prefix, const Settings& settings, std::vector<AssetDependency>& dependencies,
	AllocatorI& allocator, const std::filesystem::path& runtime, Error& error)
{
	const ReflectType* type = findReflectType(component.c_str());
	if (NULL == type) { type = findReflectType((component + "Component").c_str()); }
	const std::string typeName = type ? type->name : component;
	MemoryBlock block(&allocator);
	MemoryWriter writer(&block);
	const uint32_t count = settings.getPropertyCount(prefix.c_str());
	if (count > UINT16_MAX || !writeText(writer, typeName, false, error)) return false;
	const auto retired = [&](const std::string& name) {
		return (typeName == "DirectionalLightComponent" && (name == "atmosphereIndex" || name == "angularDiameter")) ||
			(typeName == "SkyLightComponent" && name == "texture") ||
			(typeName == "MeshComponent" && name == "materials");
	};
	uint16_t fields = 0;
	for (uint32_t i = 0; i < count; ++i) if (!retired(stringValue(settings.getPropertyName(prefix.c_str(), i)))) ++fields;
	writeLE(&writer, fields, &error);
	void* defaults = type ? type->copy(nullptr) : nullptr;
	bool valid = true;
	for (uint32_t i = 0; i < count && valid; ++i)
	{
		const std::string name = stringValue(settings.getPropertyName(prefix.c_str(), i));
		if (retired(name)) continue;
		std::string value = stringValue(settings.get((prefix + "/" + name).c_str()));
		if (typeName == "MeshComponent" && name == "handle")
		{
			const std::string materials = stringValue(settings.get((prefix + "/materials").c_str()));
			if (!words(materials.c_str()).empty())
			{
				value = meshVariant(runtime, value, materials, error);
				if (value.empty()) { valid = false; break; }
			}
		}
		const ReflectField* property = findReflectField(type, name.c_str());
		if (type && !property) { valid = false; break; }
		if (property && property->kind != ReflectKind::Asset && property->kind != ReflectKind::Entity)
			valid = property->write(defaults, value.c_str());
		uint32_t assetType = property ? property->assetType : 0;
		const StringView declared = settings.get((prefix + "/@assets/" + name).c_str());
		if (!declared.isEmpty())
		{
			uint32_t declaredType = 0;
			valid &= fromString(&declaredType, declared);
			valid &= !property || (property->kind == ReflectKind::Asset
				&& property->assetType == declaredType);
			assetType = declaredType;
		}
		valid &= writeText(writer, name, false, error) && writeText(writer, value, true, error);
		if (assetType)
			valid &= writeReference(writer, value.c_str(), assetType, dependencies, error, true);
		else writeLE(&writer, UINT32_MAX, &error);
	}
	if (type) type->destroy(defaults);
	if (!valid || !error.isOk()) return false;
	writeLE(&output, kSceneReflectedComponent, &error);
	writeLE(&output, uint32_t(writer.seek()), &error);
	write(&output, block.more(), int32_t(writer.seek()), &error);
	return error.isOk();
}

int main(int _argc, const char* _argv[])
{
	const CommandLineOption options[] = {
		{ 'f', NULL, 1, "<file>", "Scene source description." },
		{ 'o', NULL, 1, "<file>", "Compiled scene asset." },
		{ 0, "runtime", 1, "<directory>", "Cooked assets for material overrides." },
		{ 'h', "help", 0, NULL, "Display help." },
	};
	CommandLine command(_argc, _argv, options, FROST_COUNTOF(options));
	const char* input = command.findOption('f');
	const char* output = command.findOption('o');
	if (NULL == input || NULL == output || command.hasArg('h', "help") || NULL != command.findUnknownOption())
	{
		frost::printf("Usage: scenec -f scene.asset -o scene.bin\n"); return 1;
	}
	const char* runtime = command.findOption("runtime");
	const std::filesystem::path runtimePath = runtime ? std::filesystem::u8path(runtime)
		: std::filesystem::u8path(output).parent_path();
	DefaultAllocator allocator;
	Error err;
	Settings settings(&allocator);
	FileReader reader;
	if (!open(&reader, input, &err)) { frost::printf("Unable to open scene: %s\n", input); return 1; }
	const int64_t sourceSize = getRemain(&reader);
	if (sourceSize < 0 || sourceSize > INT32_MAX) { close(&reader); return 1; }
	std::vector<uint8_t> source(size_t(sourceSize), uint8_t{});
	read(&reader, source.data(), int32_t(source.size()), &err);
	close(&reader); // Parsing must never keep the authoring file locked.
	if (!err.isOk()) return 1;
	frost::printf("Parsing scene source...\n"); std::fflush(stdout);
	settings.load(source.data(), uint32_t(source.size()));
	Guid guid;
	bool valid = err.isOk() && fromString(&guid, settings.get("guid")) && isValid(guid);
	const auto entities = words(settings.get("entities"));
	std::unordered_map<std::string, uint32_t> indices;
	for (uint32_t i = 0; i < entities.size(); ++i) valid &= indices.emplace(entities[i], i).second;
	frost::printf("Compiling %u entities...\n", uint32_t(entities.size())); std::fflush(stdout);
	std::vector<uint32_t> parents;
	std::vector<AssetDependency> dependencies;
	MemoryBlock block(&allocator);
	MemoryWriter writer(&block);
	writeLE(&writer, uint32_t(entities.size()), &err);
	for (uint32_t ii = 0; ii < entities.size() && valid; ++ii)
	{
		const std::string prefix = "entities/" + entities[ii];
		const StringView parent = settings.get((prefix + "/parent").c_str());
		const auto found = indices.find(stringValue(parent));
		const uint32_t parentIndex = found == indices.end() ? UINT32_MAX : found->second;
		parents.push_back(parentIndex);
		valid = entities[ii].size() <= UINT16_MAX
			&& (parent.isEmpty() || parentIndex != UINT32_MAX);
		writeLE(&writer, parentIndex, &err);
		writeLE(&writer, uint16_t(entities[ii].size()), &err);
		write(&writer, entities[ii].data(), int32_t(entities[ii].size()), &err);
		const auto components = words(settings.get((prefix + "/components").c_str()));
		valid &= components.size() <= UINT16_MAX;
		writeLE(&writer, uint16_t(components.size()), &err);
		for (uint32_t jj = 0; jj < components.size() && valid; ++jj)
		{
			valid = entityIndex(components, components[jj].c_str()) == jj;
			if (valid) { valid = writeComponent(writer, components[jj], prefix + "/" + components[jj], settings, dependencies, allocator, runtimePath, err); }
		}
		if ((ii + 1) % 2000 == 0 || ii + 1 == entities.size())
		{
			frost::printf("Compiling scene: %u/%u entities\n", ii + 1, uint32_t(entities.size()));
			std::fflush(stdout);
		}
	}
	for (uint32_t ii = 0; ii < parents.size() && valid; ++ii)
	{
		uint32_t parent = ii, depth = 0;
		while (parent != UINT32_MAX && depth++ < parents.size()) { parent = parents[parent]; }
		valid = parent == UINT32_MAX;
	}
	if (!valid || !err.isOk()) { frost::printf("Invalid scene: %s\n", input); return 1; }
	AssetHeader header;
	header.type = kAssetTypeScene; header.payloadVersion = kSceneVersion; header.guid = guid;
	header.dependencyCount = uint32_t(dependencies.size());
	header.payloadOffset = kAssetHeaderSize + header.dependencyCount * kAssetDependencySize;
	header.payloadSize = uint32_t(writer.seek());
	std::vector<uint8_t> bytes(size_t(header.payloadOffset) + header.payloadSize);
	writeAssetHeader(bytes.data(), uint32_t(bytes.size()), header, &err);
	for (uint32_t i = 0; i < dependencies.size(); ++i)
	{
		writeAssetDependency(bytes.data() + kAssetHeaderSize + i * kAssetDependencySize,
			kAssetDependencySize, dependencies[i], &err);
	}
	memCopy(bytes.data() + header.payloadOffset, block.more(), header.payloadSize);
	Memory memory{bytes.data(), uint32_t(bytes.size())};
	if (!err.isOk() || !validateSceneAsset(&memory, &err))
	{
		frost::printf("Invalid compiled scene; output left unchanged: %s\n", output); return 1;
	}
	FileWriter file;
	if (!open(&file, output, false, &err)) { frost::printf("Unable to write scene: %s\n", output); return 1; }
	write(&file, bytes.data(), int32_t(bytes.size()), &err);
	close(&file);
	if (!err.isOk()) { remove(output); return 1; }
	return 0;
}
