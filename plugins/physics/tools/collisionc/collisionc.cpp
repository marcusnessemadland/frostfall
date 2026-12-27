/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include <physics/physics.h>
#include <frost/file.h>
#include <frost/settings.h>
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#include <math.h>
#include <stdio.h>

static bool appendMesh(const cgltf_node& _node, JPH::Array<JPH::Vec3>& _points)
{
	float matrix[16];
	cgltf_node_transform_world(&_node, matrix);
	frost::Vec3 x{matrix[0],matrix[1],matrix[2]}, y{matrix[4],matrix[5],matrix[6]};
	frost::Vec3 z{matrix[8],matrix[9],matrix[10]};
	bool mirror = frost::dot(x, frost::cross(y, z)) < 0;
	for (size_t i = 0; i < _node.mesh->primitives_count; ++i)
	{
		const auto& primitive = _node.mesh->primitives[i];
		const auto* positions = cgltf_find_accessor(&primitive, cgltf_attribute_type_position, 0);
		if (!positions || positions->type != cgltf_type_vec3 || primitive.type != cgltf_primitive_type_triangles
			|| primitive.has_draco_mesh_compression || primitive.targets_count || _node.skin) { return false; }
		size_t count = primitive.indices ? primitive.indices->count : positions->count;
		if (!count || count % 3 || count > INT32_MAX / 12 - _points.size()
			|| positions->count > INT32_MAX / 12 || (primitive.indices && primitive.indices->is_sparse)) { return false; }
		JPH::Array<float> coords(positions->count * 3);
		if (cgltf_accessor_unpack_floats(positions, coords.data(), coords.size()) != coords.size()) { return false; }
		for (size_t j = 0; j < count; j += 3)
		{
			JPH::Vec3 face[3];
			for (uint32_t k = 0; k < 3; ++k)
			{
				size_t index = j + (mirror && k ? 3-k : k);
				if (primitive.indices) { index = cgltf_accessor_read_index(primitive.indices, index); }
				if (index >= positions->count) { return false; }
				const float* v = &coords[index * 3];
				frost::Vec3 p = frost::mul(frost::Vec3{ v[0], v[1], v[2] }, matrix);
				if (!isfinite(p.x) || !isfinite(p.y) || !isfinite(p.z)) { return false; }
				face[k] = JPH::Vec3(p.x, p.y, p.z);
			}
			if ((face[1]-face[0]).Cross(face[2]-face[0]).LengthSq() > 0)
			{
				_points.insert(_points.end(), face, face + 3);
			}
		}
	}
	return true;
}

static bool importGeometry(const frost::FilePath& _source, JPH::Array<JPH::Vec3>& _points)
{
	cgltf_options options{};
	cgltf_data* data = NULL;
	if (cgltf_parse_file(&options, _source.getCPtr(), &data) != cgltf_result_success) { return false; }
	bool valid = cgltf_load_buffers(&options, data, _source.getCPtr()) == cgltf_result_success
		&& cgltf_validate(data) == cgltf_result_success;
	const cgltf_scene* scene = data->scene ? data->scene : data->scenes_count ? data->scenes : NULL;
	for (size_t i = 0; valid && i < data->nodes_count; ++i)
	{
		const auto& node = data->nodes[i];
		if (!node.mesh) { continue; }
		const cgltf_node* root = &node;
		while (root->parent) { root = root->parent; }
		size_t j = 0;
		while (scene && j < scene->nodes_count && scene->nodes[j] != root) { ++j; }
		if (!scene || j < scene->nodes_count) { valid = appendMesh(node, _points); }
	}
	cgltf_free(data);
	return valid && !_points.empty();
}

static bool cook(const char* _recipe, const char* _output)
{
	using namespace frost;
	DefaultAllocator allocator;
	Error error;
	FileReader reader;
	Settings settings(&allocator);
	if (!reader.open(_recipe, &error)) { return false; }
	settings.read(&reader, &error);
	reader.close();
	AssetHeader header;
	if (!error.isOk() || !fromString(&header.guid, settings.get("guid")) || !isValid(header.guid)) { return false; }
	FilePath source(FilePath(_recipe).getPath());
	source.join(settings.get("source"));
	if (strCmpI(source.getExt(), ".gltf") && strCmpI(source.getExt(), ".glb")) { return false; }
	bool convex = 0 == strCmp(settings.get("shape"), "convex");
	if (!convex && strCmp(settings.get("shape"), "mesh")) { return false; }
	JPH::Array<JPH::Vec3> points;
	if (!importGeometry(source, points)) { return false; }
	if (convex)
	{
		auto result = JPH::ConvexHullShapeSettings(points).Create();
		if (!result.IsValid()) { return false; }
		auto* hull = static_cast<const JPH::ConvexHullShape*>(result.Get().GetPtr());
		if (hull->GetVolume() <= 0 || hull->GetNumPoints() < 4) { return false; }
		points.clear();
		for (uint32_t i = 0; i < hull->GetNumPoints(); ++i)
		{
			points.push_back(hull->GetPoint(i) + hull->GetCenterOfMass());
		}
	}
	header.type = kAssetTypeCollision;
	header.payloadVersion = 1;
	header.payloadSize = 8 + uint32_t(points.size()) * 12;
	uint8_t bytes[kAssetHeaderSize];
	writeAssetHeader(bytes, sizeof(bytes), header, &error);
	char suffix[37], path[kMaxFilePath];
	toString(suffix, sizeof(suffix), generateGuid(&error));
	if (!error.isOk() || frost::snprintf(path, sizeof(path), "%s.%s.tmp", _output, suffix) >= int(sizeof(path)))
	{
		return false;
	}
	FileWriter writer;
	if (!writer.open(path, false, &error)) { return false; }
	write(&writer, bytes, sizeof(bytes), &error);
	writeLE(&writer, uint32_t(convex), &error);
	writeLE(&writer, uint32_t(points.size()), &error);
	for (const auto& point : points)
	{
		for (uint32_t axis = 0; axis < 3; ++axis)
		{
			uint32_t bits = floatToBits(point[axis]);
			writeLE(&writer, bits, &error);
		}
	}
	writer.close();
	if (error.isOk() && frost::move(path, _output, &error)) { return true; }
	frost::remove(path);
	return false;
}

int main(int _argc, const char* _argv[])
{
	if (_argc != 5 || strcmp(_argv[1], "--config") || strcmp(_argv[3], "-o"))
	{
		fprintf(stderr, "Usage: collisionc --config recipe.asset -o shape.bin\n");
		return 1;
	}
	JPH::RegisterDefaultAllocator();
	if (cook(_argv[2], _argv[4])) { return 0; }
	fprintf(stderr, "Cannot cook %s. Expected triangle geometry and shape=mesh or convex.\n", _argv[2]);
	return 1;
}
