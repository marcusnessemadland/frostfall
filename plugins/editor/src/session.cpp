/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "session.h"
#include <frost/profiler.h>
#include <algorithm>

namespace frost::editor
{
	Session::Session(App& value, const EditorDesc& config)
		: app(value), world(value.getWorld()), desc(config),
		  project(fs::weakly_canonical(fs::u8path(config.projectPath))),
		  source(fs::weakly_canonical(project / fs::u8path(config.offlinePath))),
		  assets(world.getAllocator(),
				 fs::weakly_canonical(project / fs::u8path(config.runtimePath)))
	{
		wchar_t path[32768];
		GetModuleFileNameW(nullptr, path, uint32_t(std::size(path)));
		executable = fs::path(path).parent_path();
		fs::create_directories(source);
		assets.scan();
		s_session = this;
		ReflectAsset<MeshHandle>::guid = static_cast<Guid (*)(MeshHandle)>(getGuid);
		ReflectAsset<TextureHandle>::guid = static_cast<Guid (*)(TextureHandle)>(getGuid);
		ReflectAsset<MaterialHandle>::guid = static_cast<Guid (*)(MaterialHandle)>(getGuid);
		ReflectAsset<MeshHandle>::resolve = [](const char* guid, MeshHandle& handle)
		{
			try
			{
				handle = {s_session->assets.load(guid, kAssetTypeMesh)};
				return true;
			}
			catch (...)
			{
				return false;
			}
		};
		ReflectAsset<TextureHandle>::resolve = [](const char* guid, TextureHandle& handle)
		{
			try
			{
				handle = {s_session->assets.load(guid, kAssetTypeTexture)};
				return true;
			}
			catch (...)
			{
				return false;
			}
		};
		ReflectAsset<MaterialHandle>::resolve = [](const char* guid, MaterialHandle& handle)
		{
			try
			{
				handle = {s_session->assets.load(guid, kAssetTypeMaterial)};
				return true;
			}
			catch (...)
			{
				return false;
			}
		};
		world.getResourceMut<SimulationResource>()->running = false;
		gameCamera = world.getResource<ActiveCameraResource>()->entity;
		CameraComponent camera;
		TransformComponent transform;
		if (auto* value = world.get<CameraComponent>(gameCamera))
			camera = *value;
		if (auto* value = world.get<TransformComponent>(gameCamera))
			transform = *value;
		editorCamera = world.spawn(camera, transform).id();
		const Vec3 forward = mul(Vec3{0, 0, 1}, transform.rotation);
		cameraYaw = frost::atan2(forward.x, forward.z);
		cameraPitch = frost::asin(frost::clamp(-forward.y, -1.0f, 1.0f));
		open({}, true);
		log("info", "Project: " + utf8(project));
		captureSaved();
		log("info", status);
		if (assets.entries.empty())
			log("info", "Runtime is empty. Compile an offline folder or scene, then open the scene .asset from the browser.");
		initializeOverlay();
	}
	Session::~Session()
	{
		cancelCompile();
		shutdownOverlay();
		ReflectAsset<MeshHandle>::guid = nullptr;
		ReflectAsset<TextureHandle>::guid = nullptr;
		ReflectAsset<MaterialHandle>::guid = nullptr;

		world.getResourceMut<ActiveCameraResource>()->entity = gameCamera;
		world.despawn(editorCamera);
		ReflectAsset<MeshHandle>::resolve = nullptr;
		ReflectAsset<TextureHandle>::resolve = nullptr;
		ReflectAsset<MaterialHandle>::resolve = nullptr;
	}
	fs::path Session::writable(const std::string& path) const
	{
		const fs::path absolute = fs::weakly_canonical(
			fs::u8path(path).is_absolute() ? fs::u8path(path) : project / fs::u8path(path));
		const auto relative = absolute.lexically_relative(source);
		if (relative.empty() || relative.is_absolute() ||
			(!relative.empty() && *relative.begin() == ".."))
			throw std::runtime_error(
				"Authoring files must stay inside the project's asset source directory.");
		return absolute;
	}
	fs::path Session::readable(const std::string& path) const
	{
		const fs::path absolute = fs::weakly_canonical(fs::u8path(path));
		for (const auto& root : {source, assets.runtime})
		{
			const auto relative = absolute.lexically_relative(root);
			if (!relative.empty() && !relative.is_absolute() && *relative.begin() != "..")
				return absolute;
		}
		throw std::runtime_error(
			"Choose an asset inside this project's source or runtime directories.");
	}
	Record* Session::record(Entity entity)
	{
		const auto it = entityIds.find(uint64_t(entity.idx) << 32 | entity.generation);
		return it == entityIds.end() ? nullptr : find(it->second);
	}
	Record& Session::addRecord(Record item)
	{
		hierarchyDirty = true;
		entityIds[uint64_t(item.entity.idx) << 32 | item.entity.generation] = item.id;
		return records.emplace(item.id, std::move(item)).first->second;
	}
	Record* Session::find(Id id)
	{
		auto it = records.find(id);
		return it == records.end() ? nullptr : &it->second;
	}
	Record& Session::track(Entity entity)
	{
		if (auto* existing = record(entity)) return *existing;
		Record item;
		item.id = nextId++;
		item.entity = entity;
		item.key = "e_" + guidText(generateGuid());
		item.name = "Entity";
		item.folder = selectedFolder;
		for (auto* type = getReflectTypes(); type; type = type->next)
			if (const void* object = type->get(world, entity)) item.authored[type->name] = fields(type, object);
		if (const auto* mesh = world.get<MeshComponent>(entity)) assets.pin(mesh->handle);
		return addRecord(std::move(item));
	}
	std::vector<Captured> Session::capture(const std::vector<Id>& ids)
	{
		std::vector<Captured> result;
		for (Id id : ids)
		{
			const Record* item = find(id);
			if (!item || !world.contains(item->entity))
				continue;
			Captured captured{id, {}};
			for (auto* type = getReflectTypes(); type; type = type->next)
				if (const void* object = type->get(world, item->entity))
					captured.values.emplace_back(type, object);
			result.push_back(std::move(captured));
		}
		return result;
	}
	void Session::restore(const std::vector<Captured>& values)
	{
		for (const Captured& saved : values)
		{
			Record* item = find(saved.id);
			if (!item || !world.contains(item->entity))
				continue;
			for (auto* type = getReflectTypes(); type; type = type->next)
				if (type->get(world, item->entity))
					type->remove(world, item->entity);
			for (const auto& value : saved.values)
				value.type->insert(world, item->entity, value.data.get());
			item->hidden = false;
		}
		for (const Captured& saved : values)
		{
			Record* item = find(saved.id);
			if (!item || !world.contains(item->entity))
				continue;
			const Record* parent = find(item->parent);
			if (parent && !parent->hidden && world.contains(parent->entity))
				world.setParent(item->entity, parent->entity);
			else
				world.removeParent(item->entity);
		}
		changed();
	}
	void Session::applyAuthored()
	{
		for (auto& [id, item] : records)
		{
			if (item.hidden || !world.contains(item.entity))
				continue;
			for (auto* type = getReflectTypes(); type; type = type->next)
				if (persistable(type) && !item.authored.contains(type->name) &&
					type->get(world, item.entity))
					type->remove(world, item.entity);
			if (const auto* parent = find(item.parent); parent && !parent->hidden)
				world.setParent(item.entity, parent->entity);
			else
				world.removeParent(item.entity);
			for (const auto& [name, properties] : item.authored)
			{
				const auto* type = findReflectType(name.c_str());
				void* object = type->getMut(world, item.entity);
				if (!object)
				{
					type->insert(world, item.entity, nullptr);
					object = type->getMut(world, item.entity);
				}
				for (const auto& [name, value] : properties)
					if (const auto* property = field(type, name))
						property->write(object, value.c_str());
			}
		}
		changed();
	}
	void Session::changed()
	{
		hierarchyDirty = true;
		if (auto* shadows = world.getResourceMut<LocalShadowResource>())
			++shadows->revision;
	}
	void Session::execute(Change change, bool persistent)
	{
		change.before = sourceState;
		change.after = persistent ? ++serial : sourceState;
		change.redo();
		if (!persistent) { browserDirty = true; ++assetVersion; }
		history.erase(history.begin() + cursor, history.end());
		history.push_back(std::move(change));
		++cursor;
		sourceState = history.back().after;
		changed();
		status = history.back().name;
	}
	void Session::undo()
	{
		if (!cursor)
			return;
		Change& change = history[cursor - 1];
		change.undo();
		browserDirty = true; ++assetVersion;
		--cursor;
		sourceState = change.before;
		changed();
		status = "Undo " + change.name;
	}
	void Session::redo()
	{
		if (cursor >= history.size())
			return;
		Change& change = history[cursor];
		change.redo();
		browserDirty = true; ++assetVersion;
		++cursor;
		sourceState = change.after;
		changed();
		status = "Redo " + change.name;
	}
	void Session::property(const std::string& componentName, const std::string& fieldName,
						   const std::string& value)
	{
		if (componentName == "NameComponent" && fieldName == "name")
		{
			rename(value);
			return;
		}
		const ReflectType* type = findReflectType(componentName.c_str());
		const ReflectField* property = type ? field(type, fieldName) : nullptr;
		if (!property)
			throw std::runtime_error("Unknown reflected property.");
		struct Edit
		{
			Id id;
			Value before, after;
			std::string authored, value;
			std::optional<std::string> materials;
		};
		std::vector<Edit> edits;
		for (Id id : selection)
		{
			Record* item = find(id);
			const void* object = item && !item->hidden ? type->get(world, item->entity) : nullptr;
			if (!object)
				continue;
			Value check(type, object);
			if (!property->write(check.data.get(), value.c_str()))
				throw std::runtime_error("Invalid value for " + componentName + "." + fieldName);
			if (property->kind == ReflectKind::Entity)
			{
				Entity target;
				reflect_detail::write(target, property->read(check.data.get()).c_str());
				const auto* targetRecord = record(target);
				if (target != Entity{} && (!world.contains(target) || !targetRecord || targetRecord->hidden))
					throw std::runtime_error("Choose an entity in the current scene.");
			}
			const std::string next = property->read(check.data.get()),
							  previous = property->read(object);
			if (previous == next &&
				(!persistable(type) || item->authored[type->name][fieldName] == next))
				continue;
			std::optional<std::string> materials;
			if (componentName == "MeshComponent" && fieldName == "handle")
				if (auto it = item->authored[type->name].find("materials");
					it != item->authored[type->name].end())
					materials = it->second;
			edits.push_back({id, Value(type, object), std::move(check),
							 persistable(type) ? item->authored[type->name][fieldName] : previous, next,
							 materials});
		}
		if (edits.empty())
			return;
		auto apply = [this, type, property, fieldName, edits](bool forward)
		{
			for (const Edit& edit : edits)
			{
				Record* item = find(edit.id);
				if (!item || item->hidden)
					continue;
				if (void* object = type->getMut(world, item->entity))
					property->assign(object, (forward ? edit.after : edit.before).data.get());
				if (persistable(type))
				{
					item->authored[type->name][fieldName] = forward ? edit.value : edit.authored;
				}
				if (std::strcmp(type->name, "MeshComponent") == 0 && fieldName == "handle")
				{
					if (!forward && edit.materials)
						item->authored[type->name]["materials"] = *edit.materials;
					else
						item->authored[type->name].erase("materials");
				}
			}
		};
		execute({"Set " + componentName + "." + fieldName, [apply] { apply(true); },
				 [apply] { apply(false); }},
				persistable(type));
	}
	void Session::component(const std::string& name, bool add)
	{
		const ReflectType* type = findReflectType(name.c_str());
		if (!type)
			throw std::runtime_error("Unknown component type.");
		std::vector<Id> ids;
		std::map<Id, Value> previous;
		std::map<Id, Fields> authored;
		for (Id id : selection)
		{
			Record* item = find(id);
			if (!item || item->hidden)
				continue;
			const void* object = type->get(world, item->entity);
			if ((object != nullptr) == add)
				continue;
			ids.push_back(id);
			if (object)
				previous.emplace(id, Value(type, object));
			if (auto it = item->authored.find(type->name); it != item->authored.end())
				authored[id] = it->second;
		}
		if (ids.empty())
			return;
		auto forward = [this, type, ids, add]
		{
			for (Id id : ids)
			{
				Record& item = *find(id);
				if (add)
				{
					type->insert(world, item.entity, nullptr);
					if (persistable(type))
						item.authored[type->name] = fields(type, type->get(world, item.entity));
				}
				else
				{
					type->remove(world, item.entity);
					item.authored.erase(type->name);
				}
			}
		};
		auto backward = [this, type, ids, add, previous, authored]
		{
			for (Id id : ids)
			{
				Record& item = *find(id);
				if (add)
				{
					type->remove(world, item.entity);
					item.authored.erase(type->name);
				}
				else
				{
					type->insert(world, item.entity, previous.at(id).data.get());
					if (auto it = authored.find(id); it != authored.end())
						item.authored[type->name] = it->second;
				}
			}
		};
		execute({std::string(add ? "Add " : "Remove ") + name, forward, backward},
				persistable(type));
	}
	std::vector<Id> Session::descendants(const std::vector<Id>& roots) const
	{
		std::set<Id> ids(roots.begin(), roots.end());
		bool progress = true;
		while (progress)
		{
			progress = false;
			for (const auto& [id, item] : records)
				if (!item.hidden && ids.contains(item.parent) && ids.insert(id).second)
					progress = true;
		}
		return {ids.begin(), ids.end()};
	}
	void Session::hide(const std::vector<Id>& ids)
	{
		for (Id id : ids)
		{
			Record* item = find(id);
			if (!item || !world.contains(item->entity))
				continue;
			for (auto* type = getReflectTypes(); type; type = type->next)
				if (type->get(world, item->entity))
					type->remove(world, item->entity);
			world.removeParent(item->entity);
			item->hidden = true;
		}
		selection.erase(
			std::remove_if(selection.begin(), selection.end(), [&](Id id)
						   { return std::find(ids.begin(), ids.end(), id) != ids.end(); }),
			selection.end());
		changed();
	}
	std::string Session::editFolder(const std::string& action, const std::string& key, const std::string& value)
	{
		if (action != "folderCreate" && !folders.contains(key)) { throw std::runtime_error("Choose an outliner folder."); }
		const auto before = folders;
		auto after = before;
		std::map<Id, std::string> previous, next;
		const std::string oldSelection = selectedFolder;
		std::string selection = key, label;
		if (action == "folderCreate" || action == "folderRename")
		{
			if (value.empty() || value.find_first_of("\r\n") != std::string::npos) { throw std::runtime_error("Enter a folder name without line breaks."); }
			const std::string parent = action == "folderCreate" ? key : folders.at(key).parent;
			if (!parent.empty() && !folders.contains(parent)) { throw std::runtime_error("Folder parent is missing."); }
			for (const auto& [id, folder] : folders)
				if (id != key && folder.parent == parent && folder.name == value) { throw std::runtime_error("A folder with that name already exists here."); }
			if (action == "folderCreate")
			{
				selection = "f_" + guidText(generateGuid()); after[selection] = {value, parent}; label = "Create Folder";
			}
			else { after[key].name = value; label = "Rename Folder"; }
		}
		else if (action == "folderMove")
		{
			if (!value.empty() && !folders.contains(value)) { throw std::runtime_error("Folder parent is missing."); }
			for (std::string parent = value; !parent.empty(); parent = folders.at(parent).parent)
				if (parent == key) { throw std::runtime_error("A folder cannot contain itself or its descendants."); }
			for (const auto& [id, folder] : folders)
				if (id != key && folder.parent == value && folder.name == after[key].name) { throw std::runtime_error("A folder with that name already exists here."); }
			after[key].parent = value; label = "Move Folder";
		}
		else if (action == "folderDelete")
		{
			selection = folders.at(key).parent;
			for (auto& [id, folder] : after) if (folder.parent == key) { folder.parent = selection; }
			for (const auto& [id, item] : records) if (item.folder == key) { previous[id] = key; next[id] = selection; }
			after.erase(key); label = "Delete Folder (Keep Contents)";
		}
		else { throw std::runtime_error("Unknown folder operation."); }
		const auto apply = [this](const auto& data, const auto& assignments, const std::string& selected)
		{
			folders = data; selectedFolder = selected; this->selection.clear();
			for (const auto& [id, folder] : assignments) if (auto* item = find(id)) { item->folder = folder; }
			++hierarchyVersion;
		};
		execute({label, [apply, after, next, selection] { apply(after, next, selection); },
			[apply, before, previous, oldSelection] { apply(before, previous, oldSelection); }});
		return selection;
	}
	void Session::moveToFolder(const std::vector<Id>& ids, const std::string& folder)
	{
		if (!folder.empty() && !folders.contains(folder)) { throw std::runtime_error("Choose an outliner folder."); }
		std::map<Id, std::string> before;
		for (Id id : descendants(ids)) if (const auto* item = find(id); item && !item->hidden) { before[id] = item->folder; }
		if (before.empty()) { return; }
		const auto apply = [this, before, folder](bool forward)
		{
			for (const auto& [id, previous] : before) if (auto* item = find(id)) { item->folder = forward ? folder : previous; }
		};
		execute({"Move to Folder", [apply] { apply(true); }, [apply] { apply(false); }});
	}
	void Session::create()
	{
		const Entity entity = world.spawn().id();
		Record& item = track(entity);
		item.name = "Entity";
		item.key = "e_" + guidText(generateGuid());
		const Id id = item.id;
		const auto values = capture({id});
		item.hidden = true;
		execute({"Create Entity",
				 [this, id, values]
				 {
					 restore(values);
					 selection = {id}; selectedFolder.clear();
				 },
				 [this, id] { hide({id}); }});
	}
	void Session::erase()
	{
		const auto ids = descendants(selection);
		if (ids.empty())
			return;
		const auto values = capture(ids);
		const auto before = selection;
		execute({"Delete Entities", [this, ids] { hide(ids); },
				 [this, values, before]
				 {
					 restore(values);
					 selection = before;
				 }});
	}
	void Session::duplicate()
	{
		const auto originals = descendants(selection);
		if (originals.empty())
			return;
		std::map<Id, Id> copies;
		std::map<Entity, Entity, bool (*)(Entity, Entity)> entities(
			[](Entity a, Entity b)
			{ return a.idx < b.idx || (a.idx == b.idx && a.generation < b.generation); });
		for (Id id : originals)
		{
			const Record& original = *find(id);
			Record copy = original;
			copy.id = nextId++;
			copy.key = "e_" + guidText(generateGuid());
			copy.name += " Copy";
			copy.saved.clear();
			copy.entity = world.spawn().id();
			for (auto* type = getReflectTypes(); type; type = type->next)
				if (auto* value = type->get(world, original.entity))
					type->insert(world, copy.entity, value);
			copies[id] = copy.id;
			entities[original.entity] = copy.entity;
			addRecord(std::move(copy));
		}
		std::vector<Id> ids;
		for (const auto& [original, id] : copies)
		{
			Record& item = *find(id);
			if (copies.contains(item.parent))
				item.parent = copies.at(item.parent);
			if (auto* parent = find(item.parent))
				world.setParent(item.entity, parent->entity);
			for (auto* type = getReflectTypes(); type; type = type->next)
			{
				void* object = type->getMut(world, item.entity);
				if (!object)
					continue;
				for (uint32_t ii = 0; ii < type->numFields; ++ii)
				{
					const auto& property = type->fields[ii];
					if (property.kind != ReflectKind::Entity)
						continue;
					Entity reference;
					if (!reflect_detail::write(reference, property.read(object).c_str()))
						continue;
					if (auto it = entities.find(reference); it != entities.end())
						property.write(object, reflect_detail::read(it->second).c_str());
				}
			}
			ids.push_back(id);
		}
		const auto values = capture(ids);
		const auto before = selection;
		hide(ids);
		execute({"Duplicate Entities",
				 [this, values, ids]
				 {
					 restore(values);
					 selection = ids; selectedFolder.clear();
				 },
				 [this, ids, before]
				 {
					 hide(ids);
					 selection = before;
				 }});
	}
	void Session::reparent(const std::vector<Id>& ids, Id parent)
	{
		std::map<Id, Id> previous;
		for (Id id : ids)
		{
			const auto children = descendants({id});
			if (id == parent ||
				std::find(children.begin(), children.end(), parent) != children.end())
				throw std::runtime_error(
					"An entity cannot be parented to itself or its descendants.");
			if (auto* item = find(id); item && !item->hidden)
				previous[id] = item->parent;
		}
		auto apply = [this, previous, parent](bool forward)
		{
			for (auto [id, old] : previous)
			{
				Record& item = *find(id);
				item.parent = forward ? parent : old;
				if (Record* target = find(item.parent))
					world.setParent(item.entity, target->entity);
				else
					world.removeParent(item.entity);
			}
		};
		execute({"Parent Entities", [apply] { apply(true); }, [apply] { apply(false); }});
	}
	void Session::rename(const std::string& name)
	{
		if (selection.size() != 1 || name.empty() ||
			name.find_first_of("\r\n") != std::string::npos)
			return;
		const Id id = selected();
		const auto before = find(id)->name;
		auto apply = [this, id](const std::string& value)
		{
			auto* item = find(id);
			item->name = value;
			if (item->authored.contains("NameComponent")) item->authored["NameComponent"]["name"] = value;
			if (const auto* type = findReflectType("NameComponent"))
				if (void* object = type->getMut(world, item->entity))
					if (const auto* name = field(type, "name"))
						name->write(object, value.c_str());
		};
		execute({"Rename Entity", [apply, name] { apply(name); },
				 [apply, before] { apply(before); }});
	}
	void Session::select(Id id, int mode)
	{
		selectedFolder.clear();
		if (!find(id) || find(id)->hidden)
		{
			selection.clear();
			return;
		}
		if (mode == 0)
			selection = {id};
		else if (mode == 1)
		{
			const auto it = std::find(selection.begin(), selection.end(), id);
			if (it == selection.end())
				selection.push_back(id);
			else
				selection.erase(it);
		}
		else
		{
			const Id first = selection.empty() ? id : selection.front();
			for (auto& [key, item] : records)
				if (!item.hidden && key >= std::min(first, id) && key <= std::max(first, id) &&
					std::find(selection.begin(), selection.end(), key) == selection.end())
					selection.push_back(key);
		}
	}
	void Session::play()
	{
		if (playing)
			return;
		std::vector<Id> ids;
		for (const auto& [id, item] : records)
			if (!item.hidden)
				ids.push_back(id);
		playEntities.clear();
		for (uint32_t i = 0; i < EcsAccess::extent(world); ++i)
		{
			const Entity entity = EcsAccess::at(world, i);
			if (world.contains(entity)) playEntities.insert(uint64_t(entity.idx) << 32 | entity.generation);
		}
		playSnapshot = capture(ids);
		playResources.clear();
		for (auto* type = getReflectTypes(); type; type = type->next)
			if (const void* value = type->getResource(world))
				playResources.emplace_back(type, value);
		playing = true;
		world.getResourceMut<SimulationResource>()->running = true;
		status = "Simulation playing";
	}
	void Session::stop()
	{
		if (!playing)
			return;
		world.getResourceMut<SimulationResource>()->running = false;
		playing = false;
		std::map<Id, bool> hidden;
		for (const auto& [id, item] : records)
			hidden[id] = item.hidden;
		restore(playSnapshot);
		for (const auto& value : playResources)
		{
			if (void* object = value.type->getResourceMut(world))
				value.type->assign(object, value.data.get());
		}
		for (const auto& [id, wasHidden] : hidden)
			if (wasHidden)
				hide({id});
		std::vector<Entity> runtimeEntities;
		for (uint32_t i = 0; i < EcsAccess::extent(world); ++i)
		{
			const Entity entity = EcsAccess::at(world, i);
			if (world.contains(entity) && !record(entity) && !playEntities.contains(uint64_t(entity.idx) << 32 | entity.generation)) runtimeEntities.push_back(entity);
		}
		for (Entity entity : runtimeEntities) if (world.contains(entity)) world.despawn(entity);
		playEntities.clear();
		applyAuthored();
		world.getResourceMut<SimulationResource>()->running = false;
		playSnapshot.clear();
		playResources.clear();
		status = "Simulation stopped; authored changes preserved";
	}
	bool Session::dirty() const
	{
		if (sourceState != savedState)
			return true;
		for (const auto& [path, document] : documents)
			if (fs::exists(path) && document.text != document.saved)
				return true;
		return false;
	}
	void Session::captureSaved()
	{
		for (auto& [id, item] : records)
			if (!item.hidden) item.saved = item.authored;
	}
	void Session::setVisible(Id id, bool visible)
	{
		auto* item = find(id);
		if (!item || item->hidden) return;
		item->previewVisible = visible;
		world.insert(item->entity, VisibilityComponent{visible});
		hierarchyDirty = true;
		if (auto* shadows = world.getResourceMut<LocalShadowResource>()) ++shadows->revision;
	}
} // namespace frost::editor
