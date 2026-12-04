/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "session.h"
#include <algorithm>
#include <cctype>

namespace frost::editor
{
	static std::string typeName(uint32_t type)
	{
		if (type == kAssetTypeMesh)
			return "Mesh";
		if (type == kAssetTypeTexture)
			return "Texture";
		if (type == kAssetTypeMaterial)
			return "Material";
		if (type == kAssetTypeScene)
			return "Scene";
		return "Source";
	}
	static std::string sourceType(const fs::path& path, const Fields& data)
	{
		if (auto it = data.find("type"); it != data.end())
		{
			std::string value = it->second;
			if (!value.empty())
				value[0] = char(std::toupper(static_cast<unsigned char>(value[0])));
			return value;
		}
		if (data.contains("entities"))
			return "Scene";
		if (data.contains("source"))
		{
			const std::string extension = fs::u8path(data.at("source")).extension().string();
			if (extension == ".obj" || extension == ".gltf" || extension == ".glb")
				return "Mesh";
			return "Texture";
		}
		return path.extension() == ".asset" ? "Material" : "Source";
	}
	std::string Session::serialize(const std::vector<Id>& ids, const std::string& guid) const
	{
		std::set<Id> included;
		for (Id id : ids) if (auto it = records.find(id); it != records.end()) included.insert(id);
		std::string output = "guid = " + guid + "\ntype = scene\nreflection = true\nentities =";
		for (Id id : ids)
		{
			auto it = records.find(id);
			if (it != records.end() && !it->second.hidden)
				output += " " + it->second.key;
		}
		output += "\n";
		for (Id id : ids)
		{
			auto it = records.find(id);
			if (it == records.end() || it->second.hidden)
				continue;
			const Record& item = it->second;
			const std::string prefix = "entities/" + item.key;
			output += "\n[" + prefix + "]\n";
			if (auto parent = records.find(item.parent);
				parent != records.end() && included.contains(item.parent) && !parent->second.hidden)
				output += "parent = " + parent->second.key + "\n";
			output += "components =";
			for (const auto& [name, properties] : item.authored)
				if (persistable(findReflectType(name.c_str())))
					output += " " + name;
			output += "\n";
			for (const auto& [name, properties] : item.authored)
			{
				const auto* type = findReflectType(name.c_str());
				if (!persistable(type))
					continue;
				output += "\n[" + prefix + "/" + name + "]\n";
				for (const auto& [key, value] : properties)
				{
					if (value.find_first_of("\r\n") != std::string::npos)
						throw std::runtime_error("Scene properties cannot contain line breaks.");
					std::string saved = value;
					if (const auto* property = field(type, key); property && property->kind == ReflectKind::Entity)
					{
						Entity reference;
						if (!reflect_detail::write(reference, value.c_str())) throw std::runtime_error("Invalid authored entity reference.");
						saved = "none";
						for (const auto& [targetId, target] : records)
							if (target.entity == reference && !target.hidden && included.contains(targetId)) { saved = target.key; break; }
						if (world.contains(reference) && saved == "none") throw std::runtime_error("Entity reference points outside the exported scene.");
					}
					output += key + " = " + saved + "\n";
				}
				for (uint32_t k = 0; k < type->numFields; ++k)
					if (type->fields[k].assetType)
						output += "\n[" + prefix + "/" + name + "/@assets]\n" + type->fields[k].name + " = " + std::to_string(type->fields[k].assetType) + "\n";
			}
			output += "\n[editor/" + item.key + "]\nname = " + item.name + "\n";
			if (!item.folder.empty()) { output += "folder = " + item.folder + "\n"; }
		}
		std::set<std::string> usedFolders;
		bool fullScene = true;
		for (const auto& [id, item] : records)
		{
			if (!item.hidden && !included.contains(id)) { fullScene = false; }
			if (!included.contains(id) || item.hidden) { continue; }
			for (std::string folder = item.folder; !folder.empty(); folder = folders.at(folder).parent) { usedFolders.insert(folder); }
		}
		if (fullScene) { for (const auto& [id, folder] : folders) { usedFolders.insert(id); } }
		if (!usedFolders.empty())
		{
			output += "\n[editor]\nfolders =";
			for (const auto& id : usedFolders) { output += " " + id; }
			output += "\n";
			for (const auto& id : usedFolders)
			{
				const auto& folder = folders.at(id);
				output += "\n[editor/folders/" + id + "]\nname = " + folder.name + "\n";
				if (!folder.parent.empty()) { output += "parent = " + folder.parent + "\n"; }
			}
		}
		return output;
	}
	fs::path Session::compiledPath(const fs::path& path) const
	{
		fs::path relative = path.lexically_relative(source);
		if (relative.empty() || *relative.begin() == "..")
			throw std::runtime_error("Asset is outside the source directory.");
		// Offline importers can publish a flat runtime directory from nested sources.
		// Rebuild an existing GUID in place instead of leaving the loaded binary stale.
		if (fs::is_regular_file(path))
		{
			const auto data = properties(documents.contains(path) ? documents.at(path).text
																		 : readText(path));
			fs::path filename = path.filename();
			filename.replace_extension(".bin");
			if (auto guid = data.find("guid"); guid != data.end())
				if (auto asset = assets.entries.find(guid->second);
					asset != assets.entries.end() && asset->second.path.filename() == filename)
					return asset->second.path;
		}
		relative.replace_extension(".bin");
		return assets.runtime / relative;
	}
	void Session::save(const fs::path& path, bool all)
	{
		if (path.empty()) throw std::runtime_error("Choose a scene filename with Save As.");
		const fs::path target = writable(utf8(path));
		std::vector<Id> ids;
		for (const auto& [id, item] : records)
			if (!item.hidden)
				ids.push_back(id);
		writeText(target, serialize(ids, sceneGuid));
		scene = target;
		savedState = sourceState;
		captureSaved();
		browserDirty = true;
		++assetVersion;
		compile(target);
		if (all)
		{
			for (auto& [file, document] : documents)
			{
				if (!fs::exists(file) || document.text == document.saved)
					continue;
				writeText(file, document.text);
				document.saved = document.text;
				if (file.extension() == ".asset")
					compile(file);
			}
		}
		status = "Saved " + utf8(target.filename()) + "; compiling authored assets";
	}
	void Session::savePrefab(const fs::path& path)
	{
		const auto ids = descendants(selection);
		if (ids.empty())
			throw std::runtime_error("Select entities to save as a prefab.");
		const fs::path target = writable(utf8(path));
		if (fs::exists(target))
			throw std::runtime_error(
				"Choose a new prefab filename to avoid overwriting an existing asset.");
		const std::string data = serialize(ids, guidText(generateGuid()));
		execute({"Save Prefab", [target, data] { writeText(target, data); },
				 [target] { fs::remove(target); }},
				false);
		compile(target);
	}
	void Session::loadDocument(const fs::path& path, bool replace)
	{
		const std::string text = readText(path);
		const auto sourceProperties = properties(text);
		if (!sourceProperties.contains("guid") || !sourceProperties.contains("entities"))
			throw std::runtime_error("This is not a scene source asset.");
		Guid parsed;
		if (!fromString(&parsed, sourceProperties.at("guid").c_str()) || !isValid(parsed))
			throw std::runtime_error("Scene source has an invalid GUID.");
		const auto keys = words(sourceProperties.at("entities"));
		if (std::set<std::string>(keys.begin(), keys.end()).size() != keys.size())
			throw std::runtime_error("Scene source has duplicate entity keys.");
		std::map<std::string, Id> ids;
		std::map<std::string, SceneFolder> preparedFolders;
		if (auto list = sourceProperties.find("editor/folders"); list != sourceProperties.end())
			for (const auto& key : words(list->second))
			{
				if (key.empty() || key.find_first_of("/\\[] \t\r\n") != std::string::npos || preparedFolders.contains(key))
					throw std::runtime_error("Invalid or duplicate outliner folder key.");
				const std::string prefix = "editor/folders/" + key;
				const auto name = sourceProperties.find(prefix + "/name"), parent = sourceProperties.find(prefix + "/parent");
				if (name == sourceProperties.end() || name->second.empty()) { throw std::runtime_error("Outliner folder name is missing."); }
				preparedFolders[key] = {name->second, parent == sourceProperties.end() ? "" : parent->second};
			}
		for (const auto& [id, folder] : preparedFolders)
		{
			size_t depth = 0;
			for (std::string parent = folder.parent; !parent.empty(); parent = preparedFolders.at(parent).parent)
			{
				if (!preparedFolders.contains(parent)) { throw std::runtime_error("Outliner folder parent is missing."); }
				if (parent == id || depth++ >= preparedFolders.size()) { throw std::runtime_error("Outliner folder hierarchy contains a cycle."); }
			}
		}
		// Validate every field on temporary typed values before changing the live world.
		struct Prepared
		{
			std::string key, name, parent, folder;
			std::vector<Value> values;
			std::map<std::string, Fields> authored;
			std::map<std::string, Fields> references;
		};
		std::vector<Prepared> prepared;
		for (const auto& key : keys)
		{
			Prepared item;
			item.key = key;
			if (auto folder = sourceProperties.find("editor/" + key + "/folder"); folder != sourceProperties.end()) { item.folder = folder->second; }
			if (!item.folder.empty() && !preparedFolders.contains(item.folder)) { throw std::runtime_error("Entity outliner folder is missing."); }
			item.name = sourceProperties.contains("editor/" + key + "/name")
							? sourceProperties.at("editor/" + key + "/name")
							: key;
			const std::string prefix = "entities/" + key;
			if (auto it = sourceProperties.find(prefix + "/parent"); it != sourceProperties.end())
				item.parent = it->second;
			const auto names = sourceProperties.find(prefix + "/components");
			for (const auto& name : words(names == sourceProperties.end() ? "" : names->second))
			{
				const ReflectType* type = findSceneReflectType(name);
				if (!persistable(type))
					throw std::runtime_error("Unsupported saved component: " + name);
				Value value(type, nullptr);
				for (uint32_t ii = 0; ii < type->numFields; ++ii)
				{
					const auto& property = type->fields[ii];
					if (auto it = sourceProperties.find(prefix + "/" + name + "/" + property.name);
						it != sourceProperties.end())
						if (property.kind == ReflectKind::Entity)
							item.references[type->name][property.name] = it->second;
						else if (!property.write(value.data.get(), it->second.c_str()))
							throw std::runtime_error("Invalid scene property: " + name + "." +
													 property.name);
				}
				item.authored[type->name] = fields(type, value.data.get());
				if (auto it = sourceProperties.find(prefix + "/" + name + "/materials");
					it != sourceProperties.end())
				{
					item.authored[type->name]["materials"] = it->second;
					if (type == findReflectType("MeshComponent"))
					{
						std::vector<MaterialHandle> overrides;
						for (const auto& reference : words(it->second))
							overrides.push_back({reference == "none"
													 ? kInvalidHandle
													 : assets.load(reference, kAssetTypeMaterial)});
						if (!overrides.empty())
						{
							auto* mesh = static_cast<MeshComponent*>(value.data.get());
							Error error;
							MeshHandle variant = createMesh(mesh->handle, overrides.data(),
															uint16_t(overrides.size()), &error);
							if (!error.isOk())
								throw std::runtime_error(string(error.getMessage()));
							assets.pin(variant);
							release(variant);
							mesh->handle = variant;
						}
					}
				}
				item.values.push_back(std::move(value));
			}
			prepared.push_back(std::move(item));
		}
		for (const auto& item : prepared)
			for (const auto& [typeName, references] : item.references)
				for (const auto& [fieldName, target] : references)
					if (!target.empty() && target != "none" && std::find(keys.begin(), keys.end(), target) == keys.end())
						throw std::runtime_error("Scene entity reference target is missing.");
		for (const auto& item : prepared)
		{
			std::string current = item.parent;
			size_t depth = 0;
			while (!current.empty())
			{
				if (current == item.key || depth++ >= prepared.size())
					throw std::runtime_error("Scene hierarchy contains a cycle.");
				const auto it =
					std::find_if(prepared.begin(), prepared.end(), [&](const Prepared& candidate)
								 { return candidate.key == current; });
				if (it == prepared.end())
					throw std::runtime_error("Scene parent is missing.");
				current = it->parent;
			}
		}
		std::map<std::string, std::string> folderIds;
		for (const auto& [id, folder] : preparedFolders) { folderIds[id] = replace ? id : "f_" + guidText(generateGuid()); }
		if (replace) { folders.clear(); selectedFolder.clear(); }
		for (const auto& [id, folder] : preparedFolders)
		{
			SceneFolder placed = folder;
			if (!placed.parent.empty()) { placed.parent = folderIds.at(placed.parent); }
			folders[folderIds.at(id)] = std::move(placed);
		}
		++hierarchyVersion;
		if (replace)
		{
			// Older scene sources omitted custom components; preserve those on legacy reloads.
			for (auto& item : prepared)
				for (const auto& [id, record] : records)
					if (record.key == item.key && !record.hidden)
						for (auto* type = getReflectTypes(); type; type = type->next)
							if (!sourceProperties.contains("reflection") && !item.authored.contains(type->name))
								if (const void* value = type->get(world, record.entity))
									item.values.emplace_back(type, value);
			std::vector<Id> old;
			for (const auto& [id, item] : records)
				if (!item.hidden)
					old.push_back(id);
			hide(old);
		}
		for (const auto& item : prepared)
		{
			Record* existing = nullptr;
			if (replace)
				for (auto& [id, record] : records)
					if (record.key == item.key)
					{
						existing = &record;
						break;
					}
			if (!existing)
			{
				Record created;
				created.id = nextId++;
				created.entity = world.spawn().id();
				created.key = replace ? item.key : "e_" + guidText(generateGuid());
				existing = &addRecord(std::move(created));
			}
			existing->name = item.name;
			existing->folder = item.folder.empty() ? "" : folderIds.at(item.folder);
			existing->hidden = false;
			existing->authored = item.authored;
			for (const auto& value : item.values)
				value.type->insert(world, existing->entity, value.data.get());
			if (const auto* names = findReflectType("NameComponent"))
				if (void* name = names->getMut(world, existing->entity))
					if (const auto* property = field(names, "name"))
						property->write(name, item.name.c_str());
			ids[item.key] = existing->id;
		}
		for (const auto& item : prepared)
		{
			Record& record = *find(ids.at(item.key));
			for (const auto& [typeName, references] : item.references)
			{
				const auto* type = findReflectType(typeName.c_str());
				void* object = type->getMut(world, record.entity);
				for (const auto& [fieldName, target] : references)
				{
					if (!target.empty() && target != "none" && !ids.contains(target)) throw std::runtime_error("Scene entity reference target is missing.");
					field(type, fieldName)->writeEntity(object, target.empty() || target == "none" ? Entity{} : find(ids.at(target))->entity);
				}
				record.authored[typeName] = fields(type, object);
			}
			record.parent = item.parent.empty() ? 0 : ids.at(item.parent);
			if (Record* parent = find(record.parent))
				world.setParent(record.entity, parent->entity);
			else
				world.removeParent(record.entity);
		}
		if (replace)
		{
			sceneGuid = sourceProperties.at("guid");
			captureSaved();
			scene = path;
			sourceState = savedState = ++serial;
			history.clear();
			cursor = 0;
			selection.clear();
		}
		changed();
	}
	void Session::open(const fs::path& path, bool empty)
	{
		stop();
		const fs::path target = empty && path.empty() ? fs::path{} : writable(utf8(path));
		if (empty)
		{
			std::vector<Id> ids;
			for (const auto& [id, item] : records)
				if (!item.hidden)
					ids.push_back(id);
			hide(ids);
			folders.clear(); selectedFolder.clear(); ++hierarchyVersion;
			scene = target;
			sceneGuid = guidText(generateGuid());
			sourceState = ++serial;
			savedState = target.empty() ? sourceState : 0;
			history.clear();
			cursor = 0;
			selection.clear();
			status = "New scene";
		}
		else
		{
			loadDocument(target, true);
			status = "Opened " + utf8(target.filename());
		}
		gameCamera = {};
		for (const auto& [id, item] : records)
		{
			if (item.hidden) continue;
			const auto* camera = world.get<CameraComponent>(item.entity);
			const auto* transform = world.get<TransformComponent>(item.entity);
			if (!camera || !transform) continue;
			gameCamera = item.entity;
			*world.getMut<CameraComponent>(editorCamera) = *camera;
			*world.getMut<TransformComponent>(editorCamera) = *transform;
			const auto direction = mul(Vec3{0, 0, 1}, transform->rotation);
			cameraYaw = frost::atan2(direction.x, direction.z);
			cameraPitch = frost::asin(frost::clamp(-direction.y, -1.0f, 1.0f));
			break;
		}
	}
	std::string Session::assetGuid(const fs::path& path)
	{
		if (path.extension() == ".asset")
		{
			const auto data =
				properties(documents.contains(path) ? documents.at(path).text : readText(path));
			if (auto it = data.find("guid"); it != data.end())
				return it->second;
		}
		for (const auto& [guid, asset] : assets.entries)
			if (asset.path == path)
				return guid;
		throw std::runtime_error(
			"This file has no asset GUID. Select a .asset description or compiled .bin asset.");
	}
	void Session::place(const fs::path& path, float x, float y)
	{
		const std::string guid = assetGuid(path);
		assets.scan();
		const auto it = assets.entries.find(guid);
		if (it == assets.entries.end())
			throw std::runtime_error("Compile this asset before placing it in the scene.");
		const auto before = selection;
		const auto previousFolders = folders;
		std::set<Id> old;
		for (const auto& [id, item] : records)
			old.insert(id);
		if (it->second.header.type == kAssetTypeMesh)
		{
			TransformComponent transform;
			const Ray r = ray(x, y);
			float distance = 10;
			pick(x, y, &distance);
			transform.position = add(r.origin, mul(r.direction, distance));
			track(world.spawn(transform, MeshComponent{MeshHandle{assets.load(guid, kAssetTypeMesh)}}).id());
		}
		else if (it->second.header.type == kAssetTypeScene)
		{
			if (path.extension() == ".asset")
				loadDocument(path, false);
			else
			{
				fs::path description;
				for (const auto& file : fs::recursive_directory_iterator(source))
					if (file.is_regular_file() && file.path().extension() == ".asset" && assetGuid(file.path()) == guid)
					{ description = file.path(); break; }
				if (description.empty()) throw std::runtime_error("This compiled scene has no source description in the project.");
				loadDocument(description, false);
			}
			const Ray r = ray(x, y);
			const Vec3 target = add(r.origin, mul(r.direction, 10.0f));
			for (auto& [id, item] : records)
				if (!old.contains(id) && (item.parent == 0 || old.contains(item.parent)))
				{
					if (auto* transform = world.getMut<TransformComponent>(item.entity))
					{
						transform->position = target;
						item.authored["TransformComponent"] =
							fields(findReflectType("TransformComponent"), transform);
					}
				}
		}
		else
			throw std::runtime_error(
				"Only meshes and scene/prefab assets can be placed in the viewport.");
		std::vector<Id> added;
		for (auto& [id, item] : records)
			if (!old.contains(id))
			{
				if (it->second.header.type == kAssetTypeMesh)
					item.name = utf8(path.stem());
				added.push_back(id);
			}
		const auto captured = capture(added);
		const auto placedFolders = folders;
		hide(added);
		execute({"Place " + utf8(path.stem()),
				 [this, captured, added, placedFolders]
				 {
					 folders = placedFolders; ++hierarchyVersion;
					 restore(captured);
					 selection = added; selectedFolder.clear();
				 },
				 [this, added, before, previousFolders]
				 {
					 folders = previousFolders; ++hierarchyVersion;
					 hide(added);
					 selection = before;
				 }});
	}
	static std::wstring argument(const fs::path& path)
	{
		std::wstring result = L"\"";
		size_t backslashes = 0;
		for (wchar_t ch : path.wstring())
		{
			if (ch == L'\\')
			{
				++backslashes;
				continue;
			}
			if (ch == L'\"')
			{
				result.append(backslashes * 2 + 1, L'\\');
				result += ch;
				backslashes = 0;
			}
			else
			{
				result.append(backslashes, L'\\');
				backslashes = 0;
				result += ch;
			}
		}
		result.append(backslashes * 2, L'\\');
		return result + L'\"';
	}
	void Session::cancelCompile()
	{
		const bool active = compiler || !compileQueue.empty();
		compileQueue.clear();
		if (compiler)
		{
			if (WaitForSingleObject(compiler, 0) != WAIT_OBJECT_0) TerminateProcess(compiler, ERROR_CANCELLED);
			WaitForSingleObject(compiler, 2000);
			readCompilerLog(true);
			CloseHandle(compiler); compiler = nullptr;
		}
		if (compilerLog) { CloseHandle(compilerLog); compilerLog = nullptr; }
		std::error_code ignored;
		if (!compilerTemporary.empty()) fs::remove(compilerTemporary, ignored);
		if (!compilerInput.empty() && compilerInput != compilerSource) fs::remove(compilerInput, ignored);
		if (active)
		{
			status = "Compilation cancelled; completed binaries and source files are preserved.";
			log("info", status);
			browserDirty = true; ++assetVersion;
		}
		compilationFailed = false;
	}
	std::string Session::sourceSignature(const fs::path& path) const
	{
		const std::string text = documents.contains(path) ? documents.at(path).text : readText(path);
		uint64_t hash = 14695981039346656037ull;
		for (unsigned char byte : text) { hash ^= byte; hash *= 1099511628211ull; }
		std::string result = std::to_string(hash);
		const auto data = properties(text);
		if (auto entry = data.find("source"); entry != data.end())
		{
			const auto input = fs::weakly_canonical(path.parent_path() / fs::u8path(entry->second));
			if (!fs::exists(input)) return result + ":missing";
			result += ":" + std::to_string(fs::file_size(input)) + ":" + std::to_string(fs::last_write_time(input).time_since_epoch().count());
		}
		return result;
	}
	void Session::log(const std::string& level, const std::string& message)
	{
		if (message.empty()) return;
		std::string text = message.substr(0, 16384);
		outputLogBytes += text.size();
		outputLog.push_back({nextLogId++, level, std::move(text)});
		while (outputLog.size() > 2000 || outputLogBytes > 1024 * 1024)
		{
			outputLogBytes -= outputLog.front().message.size();
			outputLog.pop_front();
		}
	}
	std::string Session::logs(uint64_t after) const
	{
		std::string result = "{\"next\":" + std::to_string(nextLogId - 1) + ",\"entries\":[";
		bool comma = false;
		for (const auto& entry : outputLog)
			if (entry.id > after)
			{
				if (comma) result += ',';
				comma = true;
				result += "{\"id\":" + std::to_string(entry.id) + ",\"level\":" + quote(entry.level) + ",\"message\":" + quote(entry.message) + "}";
			}
		return result + "]}";
	}
	void Session::readCompilerLog(bool flush)
	{
		const auto now = GetTickCount64();
		if (!flush && now < compilerLogPoll) return;
		compilerLogPoll = now + 100;
		std::ifstream input(compilerLogPath, std::ios::binary);
		if (!input) return;
		input.seekg(std::streamoff(compilerLogOffset));
		char buffer[65536];
		do
		{
			input.read(buffer, sizeof(buffer));
			const auto size = input.gcount();
			compilerLogOffset += uint64_t(size);
			compilerLogPartial.append(buffer, size_t(size));
			size_t begin = 0, end;
			while ((end = compilerLogPartial.find_first_of("\r\n", begin)) != std::string::npos)
			{
				log("output", compilerLogPartial.substr(begin, end - begin));
				begin = end + 1;
			}
			compilerLogPartial.erase(0, begin);
			if (compilerLogPartial.size() > 16384)
			{
				log("output", compilerLogPartial);
				compilerLogPartial.clear();
			}
		} while (flush && input);
		if (flush && !compilerLogPartial.empty())
		{
			log("output", compilerLogPartial);
			compilerLogPartial.clear();
		}
	}
	static std::string compilerName(const std::string& type)
	{
		return type == "Scene" ? "scenec" : type == "Mesh" ? "meshc" :
			type == "Texture" ? "texturec" : type == "Material" ? "materialc" : "";
	}
	void Session::compile(const fs::path& path)
	{
		const fs::path target = writable(utf8(path));
		if (target.extension() != ".asset")
			throw std::runtime_error("Compile the .asset description for this source file.");
		if (compiler)
		{
			compileQueue.push_back([this, target] { compile(target); });
			++compileTotal;
			return;
		}
		const auto inputText = documents.contains(target) ? documents.at(target).text : readText(target);
		const auto data = properties(inputText);
		const std::string tool = compilerName(sourceType(target, data));
		if (tool.empty()) throw std::runtime_error("Unsupported asset compiler type: " + utf8(target));
		const fs::path compilerPath = executable / (tool + ".exe");
		if (!fs::exists(compilerPath)) throw std::runtime_error("Build " + tool + " before compiling this asset.");
		const auto sourceGuid = data.find("guid");
		Guid parsedGuid;
		if (sourceGuid == data.end() || !fromString(&parsedGuid, sourceGuid->second.c_str()) || !isValid(parsedGuid))
			throw std::runtime_error("Compile an asset description with a valid GUID: " + utf8(target));
		if (auto it = documents.find(target); it != documents.end() && it->second.text != it->second.saved)
		{
			writeText(target, it->second.text);
			it->second.saved = it->second.text;
		}
		if (compileTotal == compileCompleted || compilationFailed)
		{
			compileTotal = 1;
			compileCompleted = compileSkipped = 0;
		}
		compilationFailed = false;
		compilerSource = target;
		compilerSignature = sourceSignature(target);
		compilerOutput = compiledPath(target);
		compilerTemporary = compilerOutput.parent_path() / ".compiling" / (guidText(parsedGuid) + ".bin");
		fs::create_directories(compilerTemporary.parent_path());
		compilerInput = target;
		if (tool == "scenec")
		{
			compilerInput = compilerTemporary.parent_path() / (guidText(parsedGuid) + ".asset");
			writeText(compilerInput, inputText);
		}
		std::wstring command = argument(compilerPath) + L" -f " + argument(compilerInput) + L" -o " + argument(compilerTemporary);
		if (tool == "scenec") { command += L" --runtime " + argument(assets.runtime); }
		if (tool == "meshc" || tool == "texturec")
		{
			command = argument(compilerPath) + L" --config " + argument(target) + L" -o " + argument(compilerTemporary);
			if (auto input = data.find("source"); input != data.end()) command += L" -f " + argument(target.parent_path() / fs::u8path(input->second));
		}
		compilerLogPath = compilerOutput.wstring() + L".compile.log";
		compilerLogOffset = compilerLogPoll = 0;
		compilerLogPartial.clear();
		SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
		compilerLog = CreateFileW(compilerLogPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
			&security, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (compilerLog == INVALID_HANDLE_VALUE)
		{
			compilerLog = nullptr;
			throw std::runtime_error("Unable to create compiler log: " + utf8(compilerLogPath));
		}
		STARTUPINFOW startup{sizeof(startup)};
		startup.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
		startup.wShowWindow = SW_HIDE;
		startup.hStdOutput = compilerLog;
		startup.hStdError = compilerLog;
		PROCESS_INFORMATION process{};
		if (!CreateProcessW(compilerPath.c_str(), command.data(), nullptr, nullptr, TRUE,
			CREATE_NO_WINDOW, nullptr, target.parent_path().c_str(), &startup, &process))
		{
			CloseHandle(compilerLog);
			compilerLog = nullptr;
			throw std::runtime_error("Unable to launch " + tool);
		}
		CloseHandle(process.hThread);
		compiler = process.hProcess;
		status = "Compiling* " + std::to_string(compileCompleted + 1) + "/" + std::to_string(compileTotal) + ": " + utf8(target.filename());
		log("info", status + " [" + tool + "]");
		log("command", utf8(compilerPath) + " -> " + utf8(compilerOutput));
	}
	void Session::pollCompiler()
	{
		if (!compiler) return;
		const bool finished = WaitForSingleObject(compiler, 0) == WAIT_OBJECT_0;
		readCompilerLog(finished);
		if (!finished) return;
		DWORD code = 0;
		GetExitCodeProcess(compiler, &code);
		CloseHandle(compiler);
		compiler = nullptr;
		CloseHandle(compilerLog);
		compilerLog = nullptr;
		try
		{
			if (compilerInput != compilerSource) fs::remove(compilerInput);
			if (code != 0 || !fs::exists(compilerTemporary))
				throw std::runtime_error("Compilation failed (exit " + std::to_string(code) + "): " + utf8(compilerSource) + ". See Output for compiler diagnostics.");
			auto bytes = readFile(compilerTemporary);
			Memory memory{bytes.data(), uint32_t(bytes.size())};
			AssetHeader header; Error validation;
			if (!readAssetHeader(&memory, &header, &validation) ||
				(header.type == kAssetTypeScene && !validateSceneAsset(&memory, &validation)))
				throw std::runtime_error("Compiler produced an invalid asset for " + utf8(compilerSource) + "; previous binary preserved.");
			if (!MoveFileExW(compilerTemporary.c_str(), compilerOutput.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
				throw std::runtime_error("Unable to publish compiled asset: " + utf8(compilerOutput));
			++compileCompleted;
			try { writeText(fs::path(compilerOutput.wstring() + L".source"), compilerSignature); }
			catch (const std::exception& error) { log("warning", error.what()); }
			log("info", "Compiled successfully: " + utf8(compilerOutput));
			browserDirty = true;
			if (compileQueue.empty())
			{
				assets.scan();
				++assetVersion;
				status = "Compile complete: " + std::to_string(compileCompleted) + " built, " + std::to_string(compileSkipped) + " skipped.";
				log("info", status);
				if (sourceType(compilerSource, properties(readText(compilerSource))) == "Scene")
					log("info", "Open " + utf8(compilerSource) + " from the asset browser to view the compiled scene.");
			}
			else
			{
				auto next = std::move(compileQueue.front());
				compileQueue.erase(compileQueue.begin());
				next();
			}
		}
		catch (const std::exception& exception)
		{
			compilationFailed = true;
			compileQueue.clear();
			fs::remove(compilerTemporary);
			assets.scan();
			browserDirty = true;
			status = exception.what();
			++assetVersion;
			log("error", status);
			throw;
		}
	}
	static std::string browserLower(std::string text)
	{
		std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
		return text;
	}
	std::string Session::browse(const fs::path& path, const std::string& search)
	{
		const fs::path directory = fs::weakly_canonical(path);
		const bool projectRoot = directory == project && source != project;
		if (!projectRoot) readable(utf8(directory));
		if (browserDirty)
		{
			browserEntries.clear();
			std::map<fs::path, const Asset*> binaries;
			for (const auto& [guid, asset] : assets.entries) binaries[asset.path] = &asset;
			std::set<fs::path> visited;
			for (const auto& root : {source, assets.runtime})
			{
				if (!fs::exists(root)) continue;
				browserEntries.push_back({root, utf8(root.filename()), browserLower(utf8(root.filename())), "Folder", "", true});
				for (const auto& file : fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied))
				{
					if (!visited.insert(file.path()).second) continue;
					if (hiddenAssetPath(file.path(), root)) continue;
					const std::string name = utf8(file.path().filename()), lower = browserLower(name), extension = browserLower(file.path().extension().string());
					if (lower == "makefile" || lower.starts_with('.')) continue;
					const bool folder = file.is_directory();
					if (!folder && extension != ".asset" && extension != ".bin" && extension != ".gltf" && extension != ".glb" && extension != ".obj" && extension != ".fbx" && extension != ".png" && extension != ".jpg" && extension != ".jpeg" && extension != ".tga" && extension != ".exr" && extension != ".hdr" && extension != ".dds" && extension != ".ktx" && extension != ".ktx2") continue;
					Fields data;
					if (!folder && extension == ".asset") data = properties(documents.contains(file.path()) ? documents.at(file.path()).text : readText(file.path()));
					std::string type = folder ? "Folder" : sourceType(file.path(), data), guid = data.contains("guid") ? data.at("guid") : "";
					if (auto binary = binaries.find(file.path()); binary != binaries.end()) { type = typeName(binary->second->header.type); guid = guidText(binary->second->header.guid); }
					browserEntries.push_back({file.path(), name, lower, type, guid, folder});
					if (!folder && extension == ".asset")
					{
						bool stale = true;
						if (auto binary = assets.entries.find(guid); binary != assets.entries.end() && fs::exists(binary->second.path))
						{
							const fs::path stamp(binary->second.path.wstring() + L".source");
							if (fs::exists(stamp)) stale = readText(stamp) != sourceSignature(file.path());
							else
							{
								stale = fs::last_write_time(file.path()) > fs::last_write_time(binary->second.path) ||
									(documents.contains(file.path()) && documents.at(file.path()).text != documents.at(file.path()).saved);
								if (data.contains("source"))
								{
									const auto raw = file.path().parent_path() / fs::u8path(data.at("source"));
									stale |= !fs::exists(raw) || fs::last_write_time(raw) > fs::last_write_time(binary->second.path);
								}
							}
						}
						browserEntries.back().stale = stale;
					}
				}
			}
			std::sort(browserEntries.begin(), browserEntries.end(), [](const auto& a, const auto& b) { return a.directory != b.directory ? a.directory : a.lowerName < b.lowerName; });
			browserDirty = false;
		}
		const auto tokens = words(browserLower(search));
		std::string output = "{\"assets\":[";
		bool comma = false;
		for (const auto& entry : browserEntries)
		{
			if (tokens.empty())
			{
				if (projectRoot ? entry.path != source && entry.path != assets.runtime : entry.path.parent_path() != directory) continue;
			}
			else
			{
				if (!projectRoot)
				{
					const auto relative = entry.path.lexically_relative(directory);
					if (relative.empty() || *relative.begin() == ".." || relative == ".") continue;
				}
				bool match = true;
				for (const auto& token : tokens)
				{
					const bool prefix = token.starts_with("sm_") || token.starts_with("m_") || token.starts_with("mi_") || token.starts_with("t_");
					match &= prefix ? entry.lowerName.starts_with(token) : entry.lowerName.find(token) != std::string::npos;
				}
				if (!match) continue;
			}
			if (comma) output += ',';
			comma = true;
			const std::string name = tokens.empty() ? entry.name : utf8(entry.path.lexically_relative(directory));
			output += "{\"name\":" + quote(name) + ",\"path\":" + quote(utf8(entry.path)) + ",\"type\":" + quote(entry.type) + ",\"directory\":" + (entry.directory ? "true" : "false") + ",\"stale\":" + (entry.stale ? "true" : "false") + ",\"guid\":" + quote(entry.guid) + "}";
		}
		return output + "]}";
	}
	void Session::compileAll()
	{
		compileAssets(source);
	}
	void Session::compileAssets(const fs::path& path, bool rebuild)
	{
		if (compiler || !compileQueue.empty()) throw std::runtime_error("Wait for the current compilation to finish.");
		const fs::path target = writable(utf8(path));
		if (!fs::exists(target)) throw std::runtime_error("Compile target does not exist: " + utf8(target));
		const bool folder = fs::is_directory(target);
		assets.scan();
		std::map<fs::path, Fields> descriptions;
		std::map<std::string, fs::path> byGuid;
		for (const auto& file : fs::recursive_directory_iterator(source))
			if (file.is_regular_file() && file.path().extension() == ".asset" && !hiddenAssetPath(file.path(), source))
			{
				auto data = properties(documents.contains(file.path()) ? documents.at(file.path()).text : readText(file.path()));
				Guid guid;
				if (!data.contains("guid") || !fromString(&guid, data.at("guid").c_str()) || !isValid(guid))
					throw std::runtime_error("Asset has no valid GUID: " + utf8(file.path()));
				const std::string canonical = guidText(guid);
				if (!byGuid.emplace(canonical, file.path()).second) throw std::runtime_error("Duplicate source asset GUID: " + utf8(file.path()));
				data["guid"] = canonical;
				descriptions[file.path()] = std::move(data);
			}
		std::vector<fs::path> roots;
		for (const auto& [file, data] : descriptions)
		{
			const auto relative = file.lexically_relative(target);
			const bool inside = !relative.empty() && *relative.begin() != "..";
			bool match = folder ? inside : file == target;
			if (!folder && data.contains("source")) match |= fs::weakly_canonical(file.parent_path() / fs::u8path(data.at("source"))) == target;
			if (match) roots.push_back(file);
		}
		std::map<fs::path, int> state;
		std::vector<fs::path> ordered;
		size_t skipped = 0;
		std::function<void(const fs::path&)> visit = [&](const fs::path& file)
		{
			if (state[file] == 2) return;
			if (state[file] == 1) throw std::runtime_error("Cyclic source asset dependency: " + utf8(file));
			state[file] = 1;
			for (const auto& [key, value] : descriptions.at(file))
				if (key != "guid")
					for (const auto& token : words(value))
					{
						Guid reference;
						if (!fromString(&reference, token.c_str()) || !isValid(reference)) continue;
						const auto id = guidText(reference);
						if (auto dependency = byGuid.find(id); dependency != byGuid.end()) visit(dependency->second);
						else if (!assets.entries.contains(id)) throw std::runtime_error("Missing asset dependency " + id + " referenced by " + utf8(file));
					}
			state[file] = 2;
			const auto& data = descriptions.at(file);
			const std::string type = sourceType(file, data), tool = compilerName(type);
			const auto binary = assets.entries.find(data.at("guid"));
			if (!rebuild && binary != assets.entries.end() && fs::exists(binary->second.path) && typeName(binary->second.header.type) == type
				&& (type != "Scene" || binary->second.header.payloadVersion == kSceneVersion))
			{
				++skipped;
				return;
			}
			if (tool.empty()) throw std::runtime_error("Unsupported compiler type: " + utf8(file));
			if (!fs::exists(executable / (tool + ".exe"))) throw std::runtime_error("Build " + tool + " before compiling " + utf8(file));
			ordered.push_back(file);
		};
		for (const auto& file : roots) visit(file);
		compileTotal = ordered.size();
		compileCompleted = 0;
		compileSkipped = skipped;
		compilationFailed = false;
		log("info", std::string(rebuild ? "Recompile " : "Compile ") + utf8(target) + ": " + std::to_string(compileTotal) + " queued, " + std::to_string(skipped) + " existing binaries skipped.");
		if (ordered.empty())
		{
			status = roots.empty() ? "No asset descriptions found for this selection." : "Nothing to compile: all selected assets have runtime binaries. Use Recompile to rebuild them.";
			log("info", status);
			return;
		}
		for (const auto& file : ordered) compileQueue.push_back([this, file] { compile(file); });
		try
		{
			auto next = std::move(compileQueue.front());
			compileQueue.erase(compileQueue.begin());
			next();
		}
		catch (const std::exception& exception)
		{
			compileQueue.clear();
			compilationFailed = true;
			status = exception.what();
			log("error", status);
			throw;
		}
	}

	std::string Session::assetProperties(const fs::path& path)
	{
		const fs::path target = readable(utf8(path));
		std::string output = "{\"fields\":[";
		if (target == scene)
			return output + "]}";
		if (target.extension() == ".asset")
		{
			if (!documents.contains(target))
			{
				const auto text = readText(target);
				documents[target] = {text, text};
			}
			bool comma = false;
			const auto values = properties(documents.at(target).text), saved = properties(documents.at(target).saved);
			if (sourceType(target, values) == "Scene")
				return "{\"fields\":[{\"key\":\"GUID\",\"value\":" + quote(values.contains("guid") ? values.at("guid") : "") +
					",\"readOnly\":true},{\"key\":\"Entities\",\"value\":" + quote(std::to_string(values.contains("entities") ? words(values.at("entities")).size() : 0)) + ",\"readOnly\":true}]}";
			for (const auto& [key, value] : values)
			{
				if (comma)
					output += ',';
				comma = true;
				output += "{\"key\":" + quote(key) + ",\"value\":" + quote(value) + ",\"saved\":" + quote(saved.contains(key) ? saved.at(key) : "—") + "}";
			}
		}
		else if (target.extension() == ".bin")
		{
			for (const auto& [guid, asset] : assets.entries)
				if (asset.path == target)
				{
					output += "{\"key\":\"GUID\",\"value\":" + quote(guid) +
							  ",\"readOnly\":true},{\"key\":\"Type\",\"value\":" +
							  quote(typeName(asset.header.type)) +
							  ",\"readOnly\":true},{\"key\":\"Payload bytes\",\"value\":" +
							  quote(std::to_string(asset.header.payloadSize)) +
							  ",\"readOnly\":true}";
					break;
				}
		}
		return output + "]}";
	}
	void Session::editAsset(const fs::path& path, const std::string& key, const std::string& value)
	{
		const fs::path target = writable(utf8(path));
		if (!documents.contains(target))
		{
			const auto text = readText(target);
			documents[target] = {text, text};
		}
		const auto before = documents.at(target).text, after = replaceProperty(before, key, value);
		browserDirty = true;
		++assetVersion;
		execute({"Set Asset " + key, [this, target, after] { documents.at(target).text = after; },
				 [this, target, before] { documents.at(target).text = before; }},
				false);
	}
	void Session::fileOperation(const std::string& action, const std::vector<std::string>& args)
	{
		browserDirty = true;
		++assetVersion;
		const fs::path target = writable(args.at(1));
		if ((action == "renameAsset" || action == "deleteAsset") &&
			target.extension() != ".asset" && !fs::is_directory(target))
			for (const auto& file : fs::recursive_directory_iterator(source))
				if (file.is_regular_file() && file.path().extension() == ".asset")
				{
					const auto data = properties(readText(file.path()));
					if (auto reference = data.find("source");
						reference != data.end() &&
						fs::weakly_canonical(file.path().parent_path() /
											 fs::u8path(reference->second)) == target)
						throw std::runtime_error("This source file is used by " +
												 utf8(file.path().filename()) +
												 ". Rename or delete its asset description first.");
				}
		if (action == "newFolder")
		{
			const fs::path name = fs::u8path(args.at(2));
			if (name.has_parent_path() || name.empty())
				throw std::runtime_error("Enter a folder name.");
			const fs::path folder = writable(utf8(target / name));
			if (fs::exists(folder))
				throw std::runtime_error("Folder already exists.");
			execute({"Create Folder", [folder] { fs::create_directory(folder); },
					 [folder]
					 {
						 if (!fs::remove(folder))
							 throw std::runtime_error("Folder is no longer empty.");
					 }},
					false);
		}
		else if (action == "import")
		{
			std::vector<std::pair<fs::path, std::shared_ptr<std::vector<uint8_t>>>> files;
			for (size_t ii = 2; ii < args.size(); ++ii)
			{
				fs::path sourcePath = fs::u8path(args[ii]);
				if (!fs::is_regular_file(sourcePath))
					throw std::runtime_error(
						"Import files individually; folder imports are not supported.");
				const auto destination = writable(utf8(target / sourcePath.filename()));
				if (fs::exists(destination))
					throw std::runtime_error("An imported filename already exists: " +
											 utf8(destination.filename()));
				files.push_back(
					{destination, std::make_shared<std::vector<uint8_t>>(readFile(sourcePath))});
				std::string extension = sourcePath.extension().string();
				std::transform(extension.begin(), extension.end(), extension.begin(),
							   [](unsigned char value) { return char(std::tolower(value)); });
				const bool mesh =
							   extension == ".obj" || extension == ".glb" || extension == ".gltf",
						   texture = extension == ".png" || extension == ".jpg" ||
									 extension == ".jpeg" || extension == ".tga" ||
									 extension == ".dds" || extension == ".hdr" ||
									 extension == ".exr" || extension == ".ktx";
				if (mesh || texture)
				{
					fs::path description = destination;
					description.replace_extension(".asset");
					if (fs::exists(description) ||
						std::any_of(files.begin(), files.end(),
									[&](const auto& file) { return file.first == description; }))
						throw std::runtime_error("An asset description already exists: " +
												 utf8(description.filename()));
					const std::string data = "guid = " + guidText(generateGuid()) +
											 "\ntype = " + (mesh ? "mesh" : "texture") +
											 "\nsource = " + utf8(destination.filename()) + "\n" +
											 (texture ? "format = RGBA8\n" : "scale = 1\n");
					files.push_back({description, std::make_shared<std::vector<uint8_t>>(
													  data.begin(), data.end())});
				}
			}
			execute({"Import Assets",
					 [files]
					 {
						 for (const auto& [path, bytes] : files)
							 writeFile(path, *bytes);
					 },
					 [files]
					 {
						 for (const auto& [path, bytes] : files)
							 fs::remove(path);
					 }},
					false);
		}
		else if (action == "renameAsset")
		{
			if (compiler)
				throw std::runtime_error("Wait for asset compilation before renaming files.");
			const fs::path name = fs::u8path(args.at(2));
			if (name.empty() || name.has_parent_path())
				throw std::runtime_error("Enter a filename.");
			const fs::path destination = writable(utf8(target.parent_path() / name));
			if (fs::exists(destination))
				throw std::runtime_error("Destination already exists.");
			const auto sceneRelative = scene.lexically_relative(target);
			if (target == scene || (fs::is_directory(target) && !sceneRelative.empty() &&
									*sceneRelative.begin() != ".."))
				throw std::runtime_error(
					"Use Save As to rename the active scene, or open another scene first.");
			if (documents.contains(target) &&
				documents.at(target).text != documents.at(target).saved)
				throw std::runtime_error("Save asset edits before renaming.");
			const bool directory = fs::is_directory(target);
			const fs::path oldCompiled = directory
											 ? assets.runtime / target.lexically_relative(source)
										 : target.extension() == ".asset" ? compiledPath(target)
																		  : fs::path{},
						   newCompiled =
							   directory ? assets.runtime / destination.lexically_relative(source)
							   : target.extension() == ".asset" ? compiledPath(destination)
																: fs::path{};
			const bool compiled = !oldCompiled.empty() && fs::exists(oldCompiled);
			if (compiled && fs::exists(newCompiled))
				throw std::runtime_error("A compiled asset already uses that filename.");
			const std::optional<SourceDocument> previous =
				documents.contains(destination) ? std::optional(documents.at(destination))
												: std::nullopt;
			execute({"Rename Asset",
					 [this, target, destination, compiled, oldCompiled, newCompiled]
					 {
						 fs::rename(target, destination);
						 if (compiled)
						 {
							 fs::create_directories(newCompiled.parent_path());
							 fs::rename(oldCompiled, newCompiled);
						 }
						 documents.erase(destination);
						 activeAsset.clear();
						 assets.scan();
					 },
					 [this, target, destination, compiled, oldCompiled, newCompiled, previous]
					 {
						 fs::rename(destination, target);
						 if (compiled)
							 fs::rename(newCompiled, oldCompiled);
						 if (previous)
							 documents[destination] = *previous;
						 else
							 documents.erase(destination);
						 activeAsset.clear();
						 assets.scan();
					 }},
					false);
		}
		else if (action == "deleteAsset")
		{
			if (compiler)
				throw std::runtime_error("Wait for asset compilation before deleting files.");
			if (target == scene)
				throw std::runtime_error(
					"Open another scene before deleting the active scene source.");
			if (fs::is_directory(target))
			{
				if (!fs::is_empty(target))
					throw std::runtime_error("Delete files before deleting their folder.");
				execute({"Delete Folder", [target] { fs::remove(target); },
						 [target] { fs::create_directory(target); }},
						false);
			}
			else
			{
				if (target.extension() == ".asset")
				{
					const auto guid = assetGuid(target);
					for (const auto& [id, item] : records)
						for (const auto& [type, fields] : item.authored)
							for (const auto& [name, value] : fields)
								if (!item.hidden && value.find(guid) != std::string::npos)
									throw std::runtime_error(
										"This asset is referenced by the active scene.");
					for (const auto& file : fs::recursive_directory_iterator(source))
						if (file.is_regular_file() && file.path() != target &&
							file.path().extension() == ".asset")
							if (readText(file.path()).find(guid) != std::string::npos)
								throw std::runtime_error("This asset is referenced by " +
														 utf8(file.path().filename()));
				}
				const auto bytes = std::make_shared<std::vector<uint8_t>>(readFile(target));
				const fs::path compiled =
					target.extension() == ".asset" ? compiledPath(target) : fs::path{};
				const auto binary = !compiled.empty() && fs::exists(compiled)
										? std::make_shared<std::vector<uint8_t>>(readFile(compiled))
										: nullptr;
				execute({"Delete Asset",
						 [this, target, compiled, binary]
						 {
							 fs::remove(target);
							 if (binary)
								 fs::remove(compiled);
							 activeAsset.clear();
						 },
						 [target, bytes, compiled, binary]
						 {
							 if (fs::exists(target))
								 throw std::runtime_error(
									 "The deleted filename is in use; undo cannot overwrite it.");
							 writeFile(target, *bytes);
							 if (binary)
								 writeFile(compiled, *binary);
						 }},
						false);
			}
		}
	}
} // namespace frost::editor
