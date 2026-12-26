/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_GRAPHICS_SKIN_IMPORT_H_HEADER_GUARD
#define FROST_GRAPHICS_SKIN_IMPORT_H_HEADER_GUARD

#include <mesh/skin.h>
#include <tinystl/unordered_set.h>

struct SkinVertex
{
	uint16_t joints[4] = {};
	float weights[4] = {};
};

struct SkinImport
{
	stl::vector<frost::MeshSkinBinding> bindings;
	stl::vector<SkinVertex> vertices;
	stl::vector<stl::string> names;
	const cgltf_node* nodes = NULL;
	float sourceToMesh[16];
};

static void skinError(const char* _message)
{
	bx::printf("glTF skin: %s\n", _message);
	exit(1);
}

// Match the pinned glTF importer's node naming rules, including unnamed nodes.
static void prepareSkinNames(SkinImport& _out, const cgltf_data& _data)
{
	stl::unordered_set<stl::string> used;
	_out.nodes = _data.nodes;
	for (cgltf_size i = 0; i < _data.nodes_count; ++i)
	{
		char suffix[32];
		bx::snprintf(suffix, sizeof(suffix), "_%u", uint32_t(i));
		const char* source = _data.nodes[i].name;
		stl::string name = NULL != source ? source : "";
		if (0 == name.size())
		{
			name = "node";
			name.append(suffix, suffix + strlen(suffix));
		}
		while (used.find(name) != used.end()) { name.append(suffix, suffix + strlen(suffix)); }
		used.insert(name);
		_out.names.push_back(name);
	}
}

static uint16_t appendSkin(SkinImport& _out, const cgltf_skin& _skin)
{
	uint32_t first = uint32_t(_out.bindings.size());
	if (!_skin.joints_count || _skin.joints_count > UINT16_MAX - first)
	{
		skinError("Invalid joint palette size.");
	}
	const cgltf_accessor* matrices = _skin.inverse_bind_matrices;
	if (NULL != matrices && (matrices->type != cgltf_type_mat4
		|| matrices->component_type != cgltf_component_type_r_32f
		|| matrices->count != _skin.joints_count)) { skinError("Invalid inverse bind matrices."); }

	for (cgltf_size i = 0; i < _skin.joints_count; ++i)
	{
		frost::MeshSkinBinding binding;
		const char* name = _out.names[_skin.joints[i] - _out.nodes].c_str();
		if (NULL == name || !*name || strlen(name) >= sizeof(binding.name))
		{
			skinError("Expected a named joint with fewer than 256 UTF-8 bytes.");
		}
		bx::strCopy(binding.name, sizeof(binding.name), name);
		bx::mtxIdentity(binding.inverseBind);
		if (NULL != matrices && !cgltf_accessor_read_float(matrices, i, binding.inverseBind, 16))
		{
			skinError("Cannot read inverse bind matrix.");
		}
		for (float value : binding.inverseBind)
		{
			if (!bx::isFinite(value)) { skinError("Non-finite inverse bind matrix."); }
		}
		_out.bindings.push_back(binding);
	}
	return uint16_t(first);
}

static void importSkinVertices(SkinImport& _out, const cgltf_primitive& _primitive
	, uint16_t _first, uint32_t _joints, size_t _base, size_t _count)
{
	const cgltf_accessor* joints = NULL;
	const cgltf_accessor* weights = NULL;
	for (cgltf_size i = 0; i < _primitive.attributes_count; ++i)
	{
		const cgltf_attribute& attr = _primitive.attributes[i];
		if (attr.type != cgltf_attribute_type_joints && attr.type != cgltf_attribute_type_weights) { continue; }
		if (attr.index != 0) { skinError("Only four influences per vertex are supported."); }
		if (attr.type == cgltf_attribute_type_joints) { joints = attr.data; }
		else { weights = attr.data; }
	}
	if (NULL == joints || NULL == weights || joints->count != _count || weights->count != _count
		|| joints->normalized || (weights->component_type != cgltf_component_type_r_32f
			&& (!weights->normalized || (weights->component_type != cgltf_component_type_r_8u
				&& weights->component_type != cgltf_component_type_r_16u)))
		|| joints->type != cgltf_type_vec4 || weights->type != cgltf_type_vec4
		|| (joints->component_type != cgltf_component_type_r_8u && joints->component_type != cgltf_component_type_r_16u))
	{
		skinError("Expected matching JOINTS_0 and WEIGHTS_0 arrays.");
	}
	_out.vertices.resize(_base + _count);
	for (size_t i = 0; i < _count; ++i)
	{
		SkinVertex& vertex = _out.vertices[_base + i];
		cgltf_uint indices[4];
		if (!cgltf_accessor_read_uint(joints, i, indices, 4)
			|| !cgltf_accessor_read_float(weights, i, vertex.weights, 4))
		{
			skinError("Cannot read vertex influences.");
		}
		float sum = 0;
		for (uint32_t j = 0; j < 4; ++j)
		{
			if (indices[j] >= _joints || !bx::isFinite(vertex.weights[j]) || vertex.weights[j] < 0)
			{
				skinError("Invalid joint index or weight.");
			}
			vertex.joints[j] = uint16_t(_first + indices[j]);
			sum += vertex.weights[j];
		}
		if (!(sum > 0) || !bx::isFinite(sum)) { skinError("Invalid weight sum."); }
		for (float& weight : vertex.weights) { weight /= sum; }
	}
}
#endif // FROST_GRAPHICS_SKIN_IMPORT_H_HEADER_GUARD
