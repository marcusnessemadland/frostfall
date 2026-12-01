/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "session.h"
#include <graphics/plugin.h>
#include <frost/profiler.h>
#include <SDL3/SDL.h>
#include <algorithm>

namespace frost::editor
{
	static const char* kindName(ReflectKind kind)
	{
		switch (kind)
		{
		case ReflectKind::Bool:
			return "Bool";
		case ReflectKind::Signed:
			return "Signed";
		case ReflectKind::Unsigned:
			return "Unsigned";
		case ReflectKind::Float:
			return "Float";
		case ReflectKind::Vector:
			return "Vector";
		case ReflectKind::Quaternion:
			return "Quaternion";
		case ReflectKind::String:
			return "String";
		case ReflectKind::Enum:
			return "Enum";
		case ReflectKind::Entity:
			return "Entity";
		case ReflectKind::Asset:
			return "Asset";
		}
		return "String";
	}
	std::string Session::nodes()
	{
		const auto now = GetTickCount64();
		if (!hierarchyDirty && (!playing || now < nextHierarchyPoll)) return hierarchyJson;
		hierarchyDirty = false;
		nextHierarchyPoll = now + 500;
		std::string result = "[";
		bool comma = false;
		for (const auto& [id, item] : records)
		{
			if (item.hidden || !world.contains(item.entity))
				continue;
			if (comma)
				result += ',';
			comma = true;
			const Record* parent = record(world.getParent(item.entity));
			result += "{\"id\":" + quote(std::to_string(id)) +
					  ",\"parent\":" + quote(std::to_string(parent ? parent->id : 0)) +
					  ",\"folder\":" + quote(item.folder) +
					  ",\"name\":" + quote(item.name) + ",\"entity\":" + quote(reflect_detail::read(item.entity)) + ",\"visible\":" + (item.previewVisible ? "true" : "false") + ",\"components\":[";
			bool separator = false;
			for (auto* type = getReflectTypes(); type; type = type->next)
				if (type->get(world, item.entity))
				{
					if (separator)
						result += ',';
					separator = true;
					result += quote(type->name);
				}
			result += "]}";
		}
		result += ']';
		if (result != hierarchyJson) { hierarchyJson = std::move(result); ++hierarchyVersion; }
		return hierarchyJson;
	}
	std::string Session::state()
	{
		selection.erase(std::remove_if(selection.begin(), selection.end(),
									   [&](Id id)
									   {
										   auto* item = find(id);
										   return !item || item->hidden ||
												  !world.contains(item->entity);
									   }),
						selection.end());
		const auto& debug = *world.getResource<GraphicsDebugSettings>();
		std::string output =
			"{\"title\":" + quote(desc.title) + ",\"scene\":" + quote(scene.empty() ? "Untitled" : utf8(scene.filename())) +
			",\"untitled\":" + (scene.empty() ? "true" : "false") +
			",\"emptyEntity\":" + quote(reflect_detail::read(Entity{})) +
			",\"dirty\":" + (dirty() ? "true" : "false") +
			",\"playing\":" + (playing ? "true" : "false") +
			",\"compiling\":" + (compiler || !compileQueue.empty() ? "true" : "false") +
			",\"logVersion\":" + std::to_string(nextLogId - 1) +
			",\"gamepadConnected\":" +
			(world.getResource<InputResource>()->gamepad.connected ? "true" : "false") +
			",\"gameMode\":" + (gameMode ? "true" : "false") + ",\"status\":" + quote(status) +
			",\"debugView\":" + std::to_string(debug.view) +
			",\"lightBudget\":" + std::to_string(debug.lightBudget) +
			",\"shadowBudget\":" + std::to_string(debug.shadowBudget) +
			",\"vertexBudget\":" + std::to_string(debug.vertexBudget) +
			",\"cursor\":" + std::to_string(cursor) +
			",\"undo\":" + quote(cursor ? "Undo " + history[cursor - 1].name : "Undo") +
			",\"redo\":" +
			quote(cursor < history.size() ? "Redo " + history[cursor].name : "Redo") +
			",\"history\":[";
		for (size_t ii = 0; ii < history.size(); ++ii)
		{
			if (ii)
				output += ',';
			output += quote(history[ii].name);
		}
		output += "],\"selected\":[";
		for (size_t ii = 0; ii < selection.size(); ++ii)
		{
			if (ii)
				output += ',';
			output += quote(std::to_string(selection[ii]));
		}
		output += "],\"selectionName\":" +
				  quote(selection.size() == 1 ? find(selection.front())->name : "") +
				  ",\"nodes\":";
		output += nodes();
		output += ",\"selectedFolder\":" + quote(selectedFolder) + ",\"folders\":[";
		bool folderComma = false;
		for (const auto& [id, folder] : folders)
		{
			if (folderComma) { output += ','; } folderComma = true;
			output += "{\"id\":" + quote(id) + ",\"name\":" + quote(folder.name) + ",\"parent\":" + quote(folder.parent) + "}";
		}
		output += "]";
		output += ",\"hierarchyVersion\":" + std::to_string(hierarchyVersion) + ",\"assetVersion\":" + std::to_string(assetVersion);
		bool comma = false;
		output += ",\"types\":[";
		comma = false;
		for (auto* type = getReflectTypes(); type; type = type->next)
		{
			if (selection.empty() || type->getResource(world))
				continue;
			bool present = true;
			for (Id id : selection)
				if (!type->get(world, find(id)->entity))
				{
					present = false;
					break;
				}
			if (present)
				continue;
			if (comma)
				output += ',';
			comma = true;
			output += quote(type->name);
		}
		output += "],\"components\":[";
		comma = false;
		if (!selection.empty())
			for (auto* type = getReflectTypes(); type; type = type->next)
			{
				bool common = true;
				for (Id id : selection)
					if (!type->get(world, find(id)->entity))
					{
						common = false;
						break;
					}
				if (!common)
					continue;
				if (comma)
					output += ',';
				comma = true;
				output +=
					"{\"name\":" + quote(type->name) + ",\"persistent\":" +
					(persistable(type) || std::strcmp(type->name, "NameComponent") == 0 ? "true"
																				   : "false") +
					",\"fields\":[";
				for (uint32_t index = 0; index < type->numFields; ++index)
				{
					const auto& property = type->fields[index];
					std::string live, value, saved;
					bool first = true, mixed = false, mixedLive = false, mixedSaved = false;
					for (Id id : selection)
					{
						Record& item = *find(id);
						const std::string current = property.read(type->get(world, item.entity));
						std::string authored = current;
						std::string baseline = "—";
						if (auto component = item.saved.find(type->name); component != item.saved.end())
							if (auto savedField = component->second.find(property.name); savedField != component->second.end()) baseline = savedField->second;
						if (auto it = item.authored.find(type->name); it != item.authored.end())
							if (auto field = it->second.find(property.name);
								field != it->second.end())
								authored = field->second;
						if (first)
						{
							live = current;
							value = authored;
							saved = baseline;
							first = false;
						}
						else { mixed |= value != authored; mixedLive |= live != current; mixedSaved |= saved != baseline; }
					}
					if (mixed)
						value = "<mixed>";
					if (mixedLive) live = "<mixed>";
					if (mixedSaved) saved = "<mixed>";
					if (property.kind == ReflectKind::Quaternion)
					{
						const auto euler = [](const std::string& text)
						{
							Quaternion rotation{0, 0, 0, 1};
							if (!reflect_detail::write(rotation, text.c_str())) return text;
							const Vec3 radians = toEuler(rotation);
							return reflect_detail::read(Vec3{toDeg(radians.x), toDeg(radians.y), toDeg(radians.z)});
						};
						value = euler(value);
						live = euler(live);
						saved = euler(saved);
					}
					if (index)
						output += ',';
					output += "{\"name\":" + quote(property.name) +
							  ",\"kind\":" + quote(kindName(property.kind)) +
							  ",\"count\":" + std::to_string(property.count) +
							  ",\"value\":" + quote(value) + ",\"live\":" + quote(live) +
							  ",\"saved\":" + quote(saved) +
							  ",\"options\":[";
					for (uint32_t option = 0; option < property.values.count; ++option)
					{
						if (option)
							output += ',';
						output += quote(property.values.names[option]);
					}
					output += "]}";
				}
				output += "]}";
			}
		return output + "]}";
	}
	std::string Session::request(const std::vector<std::string>& args)
	{
		FROST_PROFILER_SCOPE("Editor::command", 0xffb080d0);
		const auto& action = args.at(0);
		const auto arg = [&](size_t index) -> const std::string& { return args.at(index); };
		if (action == "canClose")
			return std::string("{\"busy\":") +
				   (busy ? "true" : "false") +
				   ",\"compiling\":" + (compiler || !compileQueue.empty() ? "true" : "false") +
				   ",\"compilationFailed\":" + (compilationFailed ? "true" : "false") + "}";
		const bool readOnly = action == "config" || action == "state" || action == "browse" ||
							  action == "assetProperties" || action == "logs";
		if (busy && !readOnly)
		{
			pendingCommands.push_back(args);
			return "{\"message\":\"Queued for the next frame boundary\"}";
		}
		if (action == "config")
			return "{\"project\":" + quote(utf8(project)) + ",\"source\":" + quote(utf8(source)) +
				   ",\"runtime\":" + quote(utf8(assets.runtime)) + "}";
		if (action == "state")
			return state();
		if (action == "logs")
			return logs(args.size() > 1 ? std::stoull(arg(1)) : 0);
		if (action == "textInput")
		{
			auto* window = static_cast<SDL_Window*>(world.getResource<DisplayResource>()->window);
			if (SDL_TextInputActive(window))
			{
				// Embedded Windows viewports do not have SDL's top-level keyboard focus.
				world.getResourceMut<InputResource>()->pendingText += arg(1);
			}
			return "{}";
		}
		if (action == "cancelCompile") { cancelCompile(); return "{}"; }
		if (action == "visibility") { setVisible(std::stoull(arg(1)), arg(2) == "true"); return "{}"; }
		if (action == "debugView")
		{
			const int view = std::stoi(arg(1));
			if (view < 0 || view >= GraphicsDebugView::Count) { throw std::runtime_error("Invalid debug view."); }
			world.getResourceMut<GraphicsDebugSettings>()->view = GraphicsDebugView::Enum(view);
			return "{}";
		}
		if (action == "budgets")
		{
			uint32_t values[3];
			for (uint32_t ii = 0; ii < 3; ++ii)
			{
				const int value = std::stoi(arg(ii + 1));
				if (value < 1 || value > 1000000) { throw std::runtime_error("Budget limits must be between 1 and 1000000."); }
				values[ii] = uint32_t(value);
			}
			auto& debug = *world.getResourceMut<GraphicsDebugSettings>();
			debug.lightBudget = values[0]; debug.shadowBudget = values[1]; debug.vertexBudget = values[2];
			return "{}";
		}
		if (action == "folderSelect")
		{
			if (!arg(1).empty() && !folders.contains(arg(1))) { throw std::runtime_error("Choose an outliner folder."); }
			selectedFolder = arg(1); selection.clear(); return "{}";
		}
		if (action == "folderCreate" || action == "folderRename" || action == "folderMove" || action == "folderDelete")
		{ return "{\"folder\":" + quote(editFolder(action, arg(1), args.size() > 2 ? arg(2) : "")) + "}"; }
		if (action == "moveToFolder")
		{
			const Id id = std::stoull(arg(1));
			moveToFolder(std::find(selection.begin(), selection.end(), id) != selection.end() ? selection : std::vector<Id>{id}, arg(2));
			return "{}";
		}
		if (action == "cameraSettings")
		{
			float values[3];
			const std::string text = arg(1) + " " + arg(2) + " " + arg(3);
			if (!reflect_detail::floats(text.c_str(), values, 3) ||
				values[0] < .01f || values[0] > 1000 ||
				values[1] < 1 || values[1] > 100 || values[2] < .01f || values[2] > 100)
				throw std::runtime_error("Invalid editor camera settings.");
			cameraSpeed = values[0];
			cameraBoost = values[1];
			cameraSensitivity = values[2];
			return "{}";
		}
		if (action == "select")
		{
			activeAsset.clear();
			select(std::stoull(arg(1)), std::stoi(arg(2)));
		}
		else if (action == "selectAll")
		{
			selectedFolder.clear();
			activeAsset.clear();
			selection.clear();
			for (const auto& [id, item] : records)
				if (!item.hidden && world.contains(item.entity))
					selection.push_back(id);
		}
		else if (action == "property")
			property(arg(1), arg(2), arg(3));
		else if (action == "rotationEuler")
		{
			float angles[3];
			if (!reflect_detail::floats(arg(3).c_str(), angles, 3))
				throw std::runtime_error("Enter three Euler angles in degrees.");
			const auto rotation = fromEuler({toRad(angles[0]), toRad(angles[1]), toRad(angles[2])});
			property(arg(1), arg(2), reflect_detail::read(rotation));
		}
		else if (action == "assetReference")
			property(arg(1), arg(2), assetGuid(fs::u8path(arg(3))));
		else if (action == "entityReference")
		{
			if (arg(3) == "0") property(arg(1), arg(2), reflect_detail::read(Entity{}));
			else
			{
				const auto* item = find(std::stoull(arg(3)));
				if (!item || item->hidden || !world.contains(item->entity)) throw std::runtime_error("Choose an entity in the current scene.");
				property(arg(1), arg(2), reflect_detail::read(item->entity));
			}
		}
		else if (action == "addComponent")
			component(arg(1), true);
		else if (action == "removeComponent")
			component(arg(1), false);
		else if (action == "create")
		{
			activeAsset.clear();
			create();
		}
		else if (action == "delete")
			erase();
		else if (action == "duplicate")
			duplicate();
		else if (action == "rename")
			rename(arg(1));
		else if (action == "reparent")
			reparent({std::stoull(arg(1))}, std::stoull(arg(2)));
		else if (action == "unparent")
			reparent(selection, 0);
		else if (action == "undo")
			undo();
		else if (action == "redo")
			redo();
		else if (action == "history")
		{
			const size_t target = std::stoull(arg(1));
			if (target > history.size())
				throw std::runtime_error("History entry is unavailable.");
			while (cursor > target)
				undo();
			while (cursor < target)
				redo();
		}
		else if (action == "mode")
		{
			pointerUp(true);
			gameMode = std::stoi(arg(1)) != 0;
		}
		else if (action == "play")
			play();
		else if (action == "stop")
			stop();
		else if (action == "tool")
		{
			pointerUp(true);
			tool = std::stoi(arg(1));
		}
		else if (action == "space")
		{
			pointerUp(true);
			space = std::stoi(arg(1));
		}
		else if (action == "snap")
		{
			snapping = arg(1) == "1";
			snap = std::stof(arg(2));
			if (!std::isfinite(snap) || snap <= 0)
				throw std::runtime_error("Snap increment must be positive.");
		}
		else if (action == "bounds")
			showBounds = arg(1) == "1";
		else if (action == "focus")
			focus();
		else if (action == "pointerDown")
		{
			activeAsset.clear();
			pointerDown(std::stoi(arg(1)), std::stoi(arg(2)), arg(3) == "1");
		}
		else if (action == "pointerMove")
			pointerMove(std::stoi(arg(1)), std::stoi(arg(2)));
		else if (action == "pointerUp")
			pointerUp();
		else if (action == "cancelDrag")
			pointerUp(true);
		else if (action == "browse")
			return browse(fs::u8path(arg(1)), arg(2));
		else if (action == "assetProperties")
		{
			const auto path = readable(arg(1));
			activeAsset = path.extension() == ".asset" && path != scene ? path : fs::path{};
			return assetProperties(path);
		}
		else if (action == "assetProperty")
			editAsset(fs::u8path(arg(1)), arg(2), arg(3));
		else if (action == "save")
		{
			if (!activeAsset.empty() && documents.contains(activeAsset))
			{
				auto& document = documents.at(activeAsset);
				writeText(activeAsset, document.text);
				document.saved = document.text;
				compile(activeAsset);
			}
			else
				save(scene);
		}
		else if (action == "saveAll")
			save(scene, true);
		else if (action == "saveAsPath")
			save(fs::u8path(arg(1)), args.size() > 2 && arg(2) == "1");
		else if (action == "savePrefab")
			savePrefab(fs::u8path(arg(1)));
		else if (action == "newScene")
		{
			activeAsset.clear();
			open(fs::u8path(arg(1)), true);
		}
		else if (action == "openScene")
		{
			activeAsset.clear();
			open(fs::u8path(arg(1)), false);
		}
		else if (action == "place")
			place(fs::u8path(arg(1)), std::stof(arg(2)), std::stof(arg(3)));
		else if (action == "compile")
			compileAssets(fs::u8path(arg(1)));
		else if (action == "recompile")
			compileAssets(fs::u8path(arg(1)), true);
		else if (action == "compileAll")
			compileAll();
		else if (action == "recompileAll")
			compileAssets(source, true);
		else if (action == "rescan")
		{
			for (auto& [file, document] : documents)
				if (fs::exists(file) && document.text == document.saved) document.text = document.saved = readText(file);
			assets.scan();
			browserDirty = true;
			++assetVersion;
		}
		else if (action == "import" || action == "newFolder" || action == "renameAsset" ||
				 action == "deleteAsset")
			fileOperation(action, args);
		else
			throw std::runtime_error("Unknown editor operation: " + action);
		return "{\"message\":" + quote(status) + "}";
	}
	void Session::beforeFrame()
	{
		auto* active = world.getResourceMut<ActiveCameraResource>();
		if (active->entity != editorCamera && world.contains(active->entity) && isVisible(world, active->entity))
			gameCamera = active->entity;
		active->entity = gameMode && world.get<CameraComponent>(gameCamera) &&
								 world.get<TransformComponent>(gameCamera) && isVisible(world, gameCamera)
							 ? gameCamera
							 : editorCamera;
		world.getResourceMut<InputResource>()->gameInput = playing && gameMode;
	}
	void Session::beforeRender()
	{
		auto* active = world.getResourceMut<ActiveCameraResource>();
		if (active->entity != editorCamera && world.get<CameraComponent>(active->entity) && isVisible(world, active->entity))
			gameCamera = active->entity;
		if (!world.get<CameraComponent>(gameCamera) || !world.get<TransformComponent>(gameCamera) || !isVisible(world, gameCamera))
			world.query<Entity, const CameraComponent&, const TransformComponent&>().each(
				[&](Entity entity, const CameraComponent&, const TransformComponent&)
				{
					if (entity != editorCamera && isVisible(world, entity) && (!world.get<CameraComponent>(gameCamera) ||
												   !world.get<TransformComponent>(gameCamera) || !isVisible(world, gameCamera)))
						gameCamera = entity;
				});
		// Match the scene camera's lens and exposure while retaining editor navigation.
		const auto* camera = world.get<CameraComponent>(gameCamera);
		*world.getMut<CameraComponent>(editorCamera) = camera && world.get<TransformComponent>(gameCamera) && isVisible(world, gameCamera)
			? *camera : CameraComponent{};
		active->entity = gameMode && world.get<CameraComponent>(gameCamera) &&
								 world.get<TransformComponent>(gameCamera) && isVisible(world, gameCamera)
							 ? gameCamera
							 : editorCamera;
	}
	void Session::tick(double delta)
	{
		if (busy)
			return;
		FROST_PROFILER_SCOPE("Editor::frame", 0xffb080d0);
		busy = true;
		try
		{
			pollCompiler();
			camera(delta);
			if (!app.update(delta))
				app.exit();
			busy = false;
			auto commands = std::move(pendingCommands);
			pendingCommands.clear();
			for (const auto& command : commands)
			{
				try
				{
					request(command);
				}
				catch (const std::exception& exception)
				{
					status = exception.what();
					log("error", status);
				}
			}
		}
		catch (...)
		{
			busy = false;
			throw;
		}
	}
} // namespace frost::editor
