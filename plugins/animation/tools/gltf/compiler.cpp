/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include "compiler.h"
#include "3rdparty/gltf_importer.h"
#include "../../src/archive.h"
#include <ozz/animation/offline/skeleton_builder.h>
#include <ozz/animation/offline/animation_builder.h>
#include <frost/file.h>
#include <frost/settings.h>
#include <stdio.h>

static bool readSkeleton(const frost::FilePath& _path, ozz::animation::Skeleton& _skeleton
	, frost::Guid& _guid)
{
	frost::FileReader reader;
	frost::Error err;
	if (!reader.open(_path, &err)) { return false; }
	int64_t size = frost::getSize(&reader);
	if (size < frost::kAssetHeaderSize || size > INT32_MAX) { return false; }

	frost::DefaultAllocator allocator;
	const frost::Memory* bytes = frost::allocMemory(&allocator, uint32_t(size));
	frost::AssetHeader header;
	bool valid = NULL != bytes && reader.read(bytes->data, int32_t(size), &err) == size
		&& frost::readAssetHeader(bytes, &header, &err)
		&& header.type == frost::kAssetTypeSkeleton && header.payloadVersion == 1
		&& !header.dependencyCount && frost::readAnimationArchive(bytes, header, _skeleton);
	frost::release(bytes);
	_guid = header.guid;
	return valid;
}

static bool cook(ozz::animation::offline::OzzImporter& _importer, const frost::Settings& _settings
	, const frost::FilePath& _recipe, bool _animation, ozz::io::MemoryStream& _stream
	, frost::AssetDependency& _dependency)
{
	ozz::io::OArchive archive(&_stream, ozz::kLittleEndian);
	if (!_animation)
	{
		ozz::animation::offline::RawSkeleton raw;
		ozz::animation::offline::OzzImporter::NodeType types = {};
		types.skeleton = true;
		if (!_importer.Import(&raw, types)) { return false; }
		auto skeleton = ozz::animation::offline::SkeletonBuilder()(raw);
		if (!skeleton || !skeleton->num_joints()) { return false; }
		archive << *skeleton;
		return true;
	}

	frost::FilePath path(_recipe.getPath());
	path.join(_settings.get("skeleton"));
	ozz::animation::Skeleton skeleton;
	_dependency.type = frost::kAssetTypeSkeleton;
	if (!readSkeleton(path, skeleton, _dependency.guid)) { return false; }

	ozz::animation::offline::RawAnimation raw;
	frost::StringView clip = _settings.get("clip");
	for (const auto& name : _importer.GetAnimationNames())
	{
		if (0 != frost::strCmp(clip, name.c_str())) { continue; }
		if (!_importer.Import(name.c_str(), skeleton, 30.f, &raw)) { return false; }
		auto animation = ozz::animation::offline::AnimationBuilder()(raw);
		if (!animation) { return false; }
		archive << *animation;
		return true;
	}
	return false;
}

static bool writeAsset(const char* _output, frost::AssetHeader _header
	, const frost::AssetDependency& _dependency, ozz::io::MemoryStream& _stream)
{
	frost::Error err;
	frost::Guid unique = frost::generateGuid(&err);
	char suffix[37];
	frost::toString(suffix, sizeof(suffix), unique);
	frost::FilePath temporary;
	char path[4096];
	if (frost::snprintf(path, sizeof(path), "%s.%s.tmp", _output, suffix) >= sizeof(path)) { return false; }
	temporary.set(path);
	frost::FileWriter writer;
	if (!err.isOk() || !writer.open(temporary, false, &err)) { return false; }
	uint8_t bytes[4096];
	_header.payloadOffset += _header.dependencyCount * frost::kAssetDependencySize;
	_header.payloadSize = uint32_t(_stream.Size());
	frost::writeAssetHeader(bytes, sizeof(bytes), _header, &err);
	writer.write(bytes, frost::kAssetHeaderSize, &err);
	if (_header.dependencyCount)
	{
		frost::writeAssetDependency(bytes, sizeof(bytes), _dependency, &err);
		writer.write(bytes, frost::kAssetDependencySize, &err);
	}
	_stream.Seek(0, _stream.kSet);
	while (err.isOk())
	{
		size_t count = _stream.Read(bytes, sizeof(bytes));
		if (!count) { break; }
		writer.write(bytes, int32_t(count), &err);
	}
	writer.close();
	if (err.isOk() && frost::move(temporary, _output, &err)) { return true; }
	frost::remove(temporary);
	return false;
}

int compileGltfAsset(int _argc, const char* const* _argv, bool _animation)
{
	if (_argc != 5 || strcmp(_argv[1], "--config") || strcmp(_argv[3], "-o"))
	{
		fprintf(stderr, "Usage: %s --config input.asset -o output.bin\n", _argv[0]);
		return 1;
	}
	frost::Error err;
	frost::DefaultAllocator allocator;
	frost::Settings settings(&allocator);
	frost::FileReader reader;
	frost::FilePath recipe(_argv[2]);
	frost::AssetHeader header;
	if (!reader.open(recipe, &err) || settings.read(&reader, &err) <= 0 || !err.isOk()
		|| !frost::fromString(&header.guid, settings.get("guid")) || !frost::isValid(header.guid))
	{
		fprintf(stderr, "Expected a readable .asset recipe with a persistent GUID.\n");
		return 1;
	}
	frost::FilePath source(recipe.getPath());
	source.join(settings.get("source"));
	GltfImporter importer;
	ozz::animation::offline::OzzImporter& gltf = importer;
	if ((frost::strCmp(source.getExt(), ".glb") && frost::strCmp(source.getExt(), ".gltf"))
		|| !gltf.Load(source.getCPtr()))
	{
		fprintf(stderr, "Cannot import glTF source %s.\n", source.getCPtr());
		return 1;
	}
	ozz::io::MemoryStream stream;
	frost::AssetDependency dependency;
	header.type = _animation ? frost::kAssetTypeAnimation : frost::kAssetTypeSkeleton;
	header.dependencyCount = _animation ? 1 : 0;
	header.payloadVersion = 1;
	if (!cook(gltf, settings, recipe, _animation, stream, dependency)
		|| stream.Size() > INT32_MAX || !writeAsset(_argv[4], header, dependency, stream))
	{
		fprintf(stderr, "Conversion failed for %s. Clip recipes require a matching clip name and cooked skeleton path.\n", _argv[2]);
		return 1;
	}
	return 0;
}
