/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef FROST_EDITOR_ASSETS_H
#define FROST_EDITOR_ASSETS_H
#include <scene/scene.h>
#include <graphics/graphics.h>
#include <frost/bounds.h>
#include <frost/settings.h>
#include <bgfx/bgfx.h>
#include <meshoptimizer/src/meshoptimizer.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace frost::editor
{
	namespace fs = std::filesystem;
	inline std::string utf8(const fs::path& path)
	{
		auto value = path.generic_u8string();
		return {reinterpret_cast<const char*>(value.data()), value.size()};
	}
	inline std::string guidText(Guid value)
	{
		char text[37];
		toString(text, sizeof(text), value);
		return text;
	}
	inline bool hiddenAssetPath(const fs::path& path, const fs::path& root)
	{
		for (const auto& part : path.lexically_relative(root))
			if (part.string().starts_with('.')) return true;
		return false;
	}
	inline std::string string(StringView value)
	{
		return {value.getPtr(), size_t(value.getLength())};
	}
	inline std::vector<uint8_t> readFile(const fs::path& path)
	{
		std::ifstream input(path, std::ios::binary | std::ios::ate);
		if (!input)
		{
			throw std::runtime_error("Unable to open " + utf8(path));
		}
		const auto size = input.tellg();
		if (size < 0 || uint64_t(size) > UINT32_MAX)
		{
			throw std::runtime_error("Asset file is too large.");
		}
		std::vector<uint8_t> bytes(static_cast<size_t>(size));
		input.seekg(0);
		if (!bytes.empty() && !input.read(reinterpret_cast<char*>(bytes.data()), size))
		{
			throw std::runtime_error("Unable to read " + utf8(path));
		}
		return bytes;
	}
	inline std::string readText(const fs::path& path)
	{
		auto bytes = readFile(path);
		return {bytes.begin(), bytes.end()};
	}
	inline void writeFile(const fs::path& path, const std::vector<uint8_t>& bytes)
	{
		fs::create_directories(path.parent_path());
		const fs::path temporary = fs::u8path(utf8(path) + "." + guidText(generateGuid()) + ".tmp");
		{
			std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
			if (!output ||
				(!bytes.empty() &&
				 !output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size())) ||
				!output.flush())
			{
				throw std::runtime_error("Unable to save " + utf8(path));
			}
		}
		DWORD failure = ERROR_SUCCESS;
		for (unsigned attempt = 0; attempt < 5; ++attempt)
		{
			if (MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return;
			failure = GetLastError();
			if (failure != ERROR_SHARING_VIOLATION && failure != ERROR_LOCK_VIOLATION && failure != ERROR_ACCESS_DENIED) break;
			Sleep(20);
		}
		throw std::runtime_error("Unable to replace " + utf8(path) + " (Windows error " + std::to_string(failure) +
			"). Saved contents retained at " + utf8(temporary));
	}
	inline void writeText(const fs::path& path, const std::string& text)
	{
		writeFile(path, {text.begin(), text.end()});
	}
	inline std::string trim(std::string text)
	{
		const auto first = text.find_first_not_of(" \t\r\n");
		return first == std::string::npos
				   ? ""
				   : text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
	}
	inline std::vector<std::string> words(const std::string& text)
	{
		std::istringstream input(text);
		std::vector<std::string> result;
		std::string word;
		while (input >> word)
		{
			result.push_back(word);
		}
		return result;
	}
	/// Small source document reader used only for preserving asset source text in the editor.
	inline std::map<std::string, std::string> properties(const std::string& text)
	{
		std::map<std::string, std::string> result;
		std::istringstream input(text);
		std::string line, section;
		while (std::getline(input, line))
		{
			line = trim(line);
			if (line.empty() || line[0] == ';' || line[0] == '#')
			{
				continue;
			}
			if (line.front() == '[' && line.back() == ']')
			{
				section = line.substr(1, line.size() - 2);
				continue;
			}
			const auto split = line.find('=');
			if (split == std::string::npos)
			{
				continue;
			}
			result[(section.empty() ? "" : section + "/") + trim(line.substr(0, split))] =
				trim(line.substr(split + 1));
		}
		return result;
	}
	inline std::string replaceProperty(const std::string& text, const std::string& key,
									   const std::string& value)
	{
		if (value.find_first_of("\r\n") != std::string::npos)
		{
			throw std::runtime_error("Asset values must fit on one line.");
		}
		std::istringstream input(text);
		std::string output, line, section;
		bool found = false;
		while (std::getline(input, line))
		{
			const std::string clean = trim(line);
			if (!clean.empty() && clean.front() == '[' && clean.back() == ']')
			{
				section = clean.substr(1, clean.size() - 2);
			}
			const auto split = clean.find('=');
			if (split != std::string::npos &&
				(section.empty() ? "" : section + "/") + trim(clean.substr(0, split)) == key)
			{
				output += trim(clean.substr(0, split)) + " = " + value + "\n";
				found = true;
			}
			else
			{
				output += line + "\n";
			}
		}
		if (!found)
		{
			output += "\n[" + key.substr(0, key.find_last_of('/')) + "]\n" +
					  key.substr(key.find_last_of('/') + 1) + " = " + value + "\n";
		}
		return output;
	}

	struct Cursor
	{
		const uint8_t* data;
		size_t size, pos = 0;
		template <typename Ty> Ty read()
		{
			if (sizeof(Ty) > size - pos)
			{
				throw std::runtime_error("Truncated compiled asset.");
			}
			Ty value;
			std::memcpy(&value, data + pos, sizeof(value));
			pos += sizeof(value);
			return value;
		}
		void skip(size_t count)
		{
			if (count > size - pos)
			{
				throw std::runtime_error("Truncated compiled asset.");
			}
			pos += count;
		}
		std::string text()
		{
			const auto length = read<uint16_t>();
			if (length > size - pos)
			{
				throw std::runtime_error("Truncated asset name.");
			}
			std::string value(reinterpret_cast<const char*>(data + pos), length);
			pos += length;
			return value;
		}
		std::string text32()
		{
			const auto length = read<uint32_t>();
			if (length > size - pos) throw std::runtime_error("Truncated reflected field.");
			std::string value(reinterpret_cast<const char*>(data + pos), length);
			pos += length;
			return value;
		}
	};
	struct PickSection
	{
		Aabb bounds = {{0, 0, 0}, {0, 0, 0}};
		std::vector<Vec3> positions;
		std::vector<uint32_t> indices;
	};
	struct Asset
	{
		fs::path path;
		AssetHeader header;
		uint16_t handle = kInvalidHandle;
		bool loading = false;
		bool hasBounds = false;
		Aabb bounds = {{0, 0, 0}, {0, 0, 0}};
		std::vector<PickSection> geometry;
	};

	class Assets
	{
	  public:
		AllocatorI* allocator;
		fs::path runtime;
		std::unordered_map<std::string, Asset> entries;
		std::set<uint16_t> pinnedMeshes;
		explicit Assets(AllocatorI* value, fs::path path)
			: allocator(value), runtime(std::move(path))
		{
		}
		~Assets()
		{
			for (auto& [key, asset] : entries)
			{
				if (asset.handle != kInvalidHandle)
				{
					drop(asset.header.type, asset.handle);
				}
			}
			for (auto handle : pinnedMeshes)
			{
				release(MeshHandle{handle});
			}
		}
		static void drop(uint32_t type, uint16_t handle)
		{
			if (type == kAssetTypeMesh)
				release(MeshHandle{handle});
			else if (type == kAssetTypeTexture)
				release(TextureHandle{handle});
			else if (type == kAssetTypeMaterial)
				release(MaterialHandle{handle});
			else if (type == kAssetTypeScene)
				release(SceneHandle{handle});
		}
		void scan()
		{
			if (!fs::exists(runtime))
			{
				return;
			}
			for (const auto& file : fs::recursive_directory_iterator(
					 runtime, fs::directory_options::skip_permission_denied))
			{
				if (hiddenAssetPath(file.path(), runtime) || !file.is_regular_file() || file.path().extension() != ".bin" ||
					file.file_size() < kAssetHeaderSize)
				{
					continue;
				}
				std::ifstream stream(file.path(), std::ios::binary);
				uint8_t bytes[kAssetHeaderSize];
				if (!stream.read(reinterpret_cast<char*>(bytes), sizeof(bytes)))
				{
					continue;
				}
				Cursor cursor{bytes, sizeof(bytes)};
				if (cursor.read<uint32_t>() != kAssetMagic ||
					cursor.read<uint16_t>() != kAssetVersion)
				{
					continue;
				}
				AssetHeader header;
				header.headerSize = cursor.read<uint16_t>();
				header.type = cursor.read<uint32_t>();
				header.payloadVersion = cursor.read<uint32_t>();
				for (auto& ch : header.guid.data)
				{
					ch = cursor.read<uint8_t>();
				}
				header.payloadOffset = cursor.read<uint32_t>();
				header.payloadSize = cursor.read<uint32_t>();
				header.dependencyOffset = cursor.read<uint32_t>();
				header.dependencyCount = cursor.read<uint32_t>();
				if (uint64_t(header.payloadOffset) + header.payloadSize > file.file_size())
				{
					continue;
				}
				const std::string key = guidText(header.guid);
				auto it = entries.find(key);
				if (it == entries.end())
				{
					Asset asset;
					asset.path = file.path();
					asset.header = header;
					entries.emplace(key, std::move(asset));
				}
				else
				{
					it->second.path = file.path();
					it->second.header = header;
					it->second.geometry.clear();
					it->second.hasBounds = false;
				}
			}
		}
		void pin(MeshHandle handle)
		{
			if (!isValid(handle) || !pinnedMeshes.insert(handle.idx).second)
			{
				return;
			}
			addRef(handle);
			const auto it = entries.find(guidText(getGuid(handle)));
			if (it != entries.end() && it->second.handle == kInvalidHandle)
			{
				it->second.handle = handle.idx;
				addRef(handle);
			}
		}
		uint16_t load(const std::string& guid, uint32_t expected = 0)
		{
			auto it = entries.find(guid);
			if (it == entries.end() || (expected && it->second.header.type != expected))
			{
				throw std::runtime_error("Compiled asset is unavailable: " + guid);
			}
			Asset& asset = it->second;
			if (asset.handle != kInvalidHandle)
			{
				return asset.handle;
			}
			if (asset.loading)
			{
				throw std::runtime_error("Cyclic asset dependency.");
			}
			asset.loading = true;
			try
			{
				auto bytes = readFile(asset.path);
				Memory view{bytes.data(), uint32_t(bytes.size())};
				Error error;
				if (!readAssetHeader(&view, &asset.header, &error))
				{
					throw std::runtime_error("Invalid compiled asset header.");
				}
				std::vector<MaterialHandle> materials;
				std::vector<TextureHandle> textures;
				std::vector<SceneDependency> dependencies;
				for (uint32_t ii = 0; ii < asset.header.dependencyCount; ++ii)
				{
					AssetDependency dependency;
					if (!readAssetDependency(&view, ii, &dependency, &error))
					{
						throw std::runtime_error("Invalid asset dependency.");
					}
					const uint16_t handle = load(guidText(dependency.guid), dependency.type);
					if (dependency.type == kAssetTypeMesh)
						dependencies.emplace_back(dependency.type, MeshHandle{ handle });
					else if (dependency.type == kAssetTypeTexture)
					{
						textures.push_back({handle});
						dependencies.emplace_back(dependency.type, TextureHandle{ handle });
					}
					else if (dependency.type == kAssetTypeMaterial)
					{
						materials.push_back({handle});
						dependencies.emplace_back(dependency.type, MaterialHandle{ handle });
					}
				}
				const Memory* memory = copyMemory(allocator, bytes.data(), uint32_t(bytes.size()));
				if (asset.header.type == kAssetTypeMesh)
					asset.handle =
						createMesh(memory, materials.data(), uint16_t(materials.size()), &error)
							.idx;
				else if (asset.header.type == kAssetTypeMaterial)
					asset.handle =
						createMaterial(memory, textures.data(), uint16_t(textures.size()), &error)
							.idx;
				else if (asset.header.type == kAssetTypeTexture)
					asset.handle = createTexture(memory, &error).idx;
				else if (asset.header.type == kAssetTypeScene)
					asset.handle = createScene(memory, dependencies.data(),
											   uint32_t(dependencies.size()), &error)
									   .idx;
				else
				{
					frost::release(memory);
					throw std::runtime_error("Unsupported asset type.");
				}
				if (!error.isOk())
				{
					throw std::runtime_error(string(error.getMessage()));
				}
				asset.loading = false;
				return asset.handle;
			}
			catch (...)
			{
				asset.loading = false;
				throw;
			}
		}
		std::vector<PickSection>& geometry(MeshHandle handle)
		{
			auto it = entries.find(guidText(getGuid(handle)));
			if (it == entries.end())
			{
				throw std::runtime_error("Mesh source geometry is unavailable.");
			}
			Asset& asset = it->second;
			if (!asset.geometry.empty())
			{
				return asset.geometry;
			}
			auto bytes = readFile(asset.path);
			Cursor reader{bytes.data() + asset.header.payloadOffset, asset.header.payloadSize};
			reader.read<uint16_t>();
			const auto slots = reader.read<uint16_t>();
			for (uint16_t ii = 0; ii < slots; ++ii)
			{
				reader.text();
				reader.skip(4);
			}
			const uint32_t sections = reader.read<uint32_t>();
			std::vector<PickSection> geometry;
			for (uint32_t ii = 0; ii < sections; ++ii)
			{
				float bounds[6];
				for (float& value : bounds)
				{
					value = reader.read<float>();
				}
				PickSection section;
				section.bounds = {{bounds[0], bounds[1], bounds[2]},
								  {bounds[3], bounds[4], bounds[5]}};
				const uint16_t stride = reader.read<uint16_t>(),
							   attributes = reader.read<uint16_t>();
				bgfx::VertexLayout layout;
				layout.begin(bgfx::RendererType::Noop);
				for (uint16_t jj = 0; jj < attributes; ++jj)
				{
					const auto attribute = reader.read<uint8_t>(), count = reader.read<uint8_t>(),
							   type = reader.read<uint8_t>(), flags = reader.read<uint8_t>();
					const auto offset = reader.read<uint16_t>();
					reader.skip(2);
					if (offset > layout.getStride())
					{
						layout.skip(uint8_t(offset - layout.getStride()));
					}
					layout.add(bgfx::Attrib::Enum(attribute), count, bgfx::AttribType::Enum(type),
							   0 != (flags & 1), 0 != (flags & 2));
				}
				if (stride > layout.getStride())
				{
					layout.skip(uint8_t(stride - layout.getStride()));
				}
				layout.end();
				const auto numVertices = reader.read<uint32_t>(),
						   numIndices = reader.read<uint32_t>(), flags = reader.read<uint32_t>();
				reader.skip(2);
				const auto vertexSize = reader.read<uint32_t>();
				if (vertexSize > reader.size - reader.pos || stride == 0 ||
					numVertices > UINT32_MAX / stride)
				{
					throw std::runtime_error("Invalid mesh vertex stream.");
				}
				std::vector<uint8_t> vertices(size_t(numVertices) * stride);
				if (flags & MeshFormat::VertexCompressed)
				{
					if (meshopt_decodeVertexBuffer(vertices.data(), numVertices, stride,
												   reader.data + reader.pos, vertexSize))
					{
						throw std::runtime_error("Unable to decode mesh vertices.");
					}
				}
				else
				{
					if (vertexSize != vertices.size())
					{
						throw std::runtime_error("Invalid mesh vertex size.");
					}
					std::memcpy(vertices.data(), reader.data + reader.pos, vertexSize);
				}
				reader.skip(vertexSize);
				const auto indexBytes = reader.read<uint32_t>();
				const size_t indexSize = flags & MeshFormat::Index32 ? 4 : 2;
				if (indexBytes > reader.size - reader.pos || numIndices > UINT32_MAX / indexSize)
				{
					throw std::runtime_error("Invalid mesh index stream.");
				}
				std::vector<uint8_t> indices(size_t(numIndices) * indexSize);
				if (flags & MeshFormat::IndexCompressed)
				{
					if (meshopt_decodeIndexBuffer(indices.data(), numIndices, indexSize,
												  reader.data + reader.pos, indexBytes))
					{
						throw std::runtime_error("Unable to decode mesh indices.");
					}
				}
				else
				{
					if (indexBytes != indices.size())
					{
						throw std::runtime_error("Invalid mesh index size.");
					}
					std::memcpy(indices.data(), reader.data + reader.pos, indexBytes);
				}
				reader.skip(indexBytes);
				section.positions.reserve(numVertices);
				section.indices.reserve(numIndices);
				for (uint32_t vertex = 0; vertex < numVertices; ++vertex)
				{
					float position[4];
					bgfx::vertexUnpack(position, bgfx::Attrib::Position, layout, vertices.data(),
									   vertex);
					section.positions.push_back({position[0], position[1], position[2]});
				}
				for (uint32_t index = 0; index < numIndices; ++index)
				{
					uint32_t value = 0;
					std::memcpy(&value, indices.data() + index * indexSize, indexSize);
					if (value >= numVertices)
					{
						throw std::runtime_error("Invalid mesh index.");
					}
					section.indices.push_back(value);
				}
				geometry.push_back(std::move(section));
			}
			asset.geometry = std::move(geometry);
			return asset.geometry;
		}
		const Aabb& bounds(MeshHandle handle)
		{
			auto it = entries.find(guidText(getGuid(handle)));
			if (it == entries.end())
				throw std::runtime_error("Mesh bounds are unavailable.");
			Asset& asset = it->second;
			if (asset.hasBounds)
				return asset.bounds;
			std::ifstream input(asset.path, std::ios::binary);
			input.seekg(asset.header.payloadOffset);
			const auto read = [&]<typename Ty>()
			{
				Ty value{};
				if (!input.read(reinterpret_cast<char*>(&value), sizeof(value)))
					throw std::runtime_error("Truncated mesh bounds.");
				return value;
			};
			read.operator()<uint16_t>();
			const auto slots = read.operator()<uint16_t>();
			for (uint16_t ii = 0; ii < slots; ++ii)
			{
				const auto length = read.operator()<uint16_t>();
				input.seekg(length + 4, std::ios::cur);
			}
			const auto sections = read.operator()<uint32_t>();
			for (uint32_t ii = 0; ii < sections; ++ii)
			{
				float value[6];
				for (float& number : value)
					number = read.operator()<float>();
				Aabb bounds{{value[0], value[1], value[2]}, {value[3], value[4], value[5]}};
				if (ii == 0)
					asset.bounds = bounds;
				else
				{
					asset.bounds.min = min(asset.bounds.min, bounds.min);
					asset.bounds.max = max(asset.bounds.max, bounds.max);
				}
				read.operator()<uint16_t>();
				const auto attributes = read.operator()<uint16_t>();
				input.seekg(attributes * 8 + 14, std::ios::cur);
				const auto vertices = read.operator()<uint32_t>();
				input.seekg(vertices, std::ios::cur);
				const auto indices = read.operator()<uint32_t>();
				input.seekg(indices, std::ios::cur);
			}
			asset.hasBounds = true;
			return asset.bounds;
		}
	};
} // namespace frost::editor
#endif
