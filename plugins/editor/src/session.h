/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef FROST_EDITOR_SESSION_H
#define FROST_EDITOR_SESSION_H
#include <windows.h>
#include <editor/plugin.h>
#include <device/device.h>
#include <frost/reflection.h>
#include <scene/reflection.h>
#include "assets.h"
#include "wire.h"
#include <functional>
#include <memory>
#include <optional>
#include <deque>
#include <unordered_set>

namespace frost::editor
{
	using Id = uint64_t;
	using Fields = std::map<std::string, std::string>;
	struct Record
	{
		Id id = 0, parent = 0;
		Entity entity;
		std::string key, name, folder;
		bool hidden = false;
		bool previewVisible = true;
		std::map<std::string, Fields> authored;
		std::map<std::string, Fields> saved;
	};
	struct SceneFolder
	{
		std::string name, parent;
	};
	struct Value
	{
		const ReflectType* type;
		std::shared_ptr<void> data;
		Value(const ReflectType* value, const void* object)
			: type(value), data(value->copy(object), value->destroy)
		{
		}
	};
	struct Captured
	{
		Id id;
		std::vector<Value> values;
	};
	struct Change
	{
		std::string name;
		std::function<void()> redo, undo;
		uint64_t before = 0, after = 0;
	};
	struct SourceDocument
	{
		std::string text, saved;
	};
	struct Ray
	{
		Vec3 origin = {0, 0, 0}, direction = {0, 0, 1};
	};
	struct LineVertex
	{
		float x, y, z;
		uint32_t color;
	};
	struct Overlay
	{
		bgfx::ViewId viewId = 0;
		bgfx::VertexLayout layout;
		bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
		std::vector<LineVertex> lines;
		float view[16], projection[16], inverse[16];
	};
	struct Session
	{
		App& app;
		World& world;
		EditorDesc desc;
		fs::path project, source, scene, executable;
		fs::path activeAsset;
		Assets assets;
		std::map<Id, Record> records;
		std::unordered_map<uint64_t, Id> entityIds;
		std::vector<Id> selection;
		std::map<std::string, SceneFolder> folders;
		std::string selectedFolder;
		std::vector<Change> history;
		std::map<fs::path, SourceDocument> documents;
		struct BrowserEntry { fs::path path; std::string name, lowerName, type, guid; bool directory; bool stale = false; };
		std::vector<BrowserEntry> browserEntries;
		bool browserDirty = true;
		bool hierarchyDirty = true, cameraNavigating = false;
		uint64_t hierarchyVersion = 0, nextHierarchyPoll = 0, assetVersion = 1;
		std::string hierarchyJson = "[]";
		std::vector<Captured> playSnapshot;
		std::unordered_set<uint64_t> playEntities;
		std::vector<Value> playResources;
		uint64_t cursor = 0, sourceState = 0, savedState = 0, serial = 0;
		Id nextId = 1;
		std::string sceneGuid, response, status = "Ready";
		bool playing = false, gameMode = false, showBounds = true, snapping = false;
		bool busy = false, dragging = false, controlSelection = false;
		bool compilationFailed = false;
		struct LogEntry { uint64_t id; std::string level, message; };
		std::deque<LogEntry> outputLog;
		uint64_t nextLogId = 1, compilerLogOffset = 0, compilerLogPoll = 0;
		std::string compilerLogPartial;
		std::string compilerSignature;
		size_t outputLogBytes = 0, compileTotal = 0, compileCompleted = 0, compileSkipped = 0;
		int tool = 0, space = 0, dragAxis = -1, hoverAxis = -1;
		Vec3 dragPlaneOrigin = {0, 0, 0}, dragPlaneNormal = {0, 0, 0}, dragPlaneStart = {0, 0, 0};
		float snap = 1, cameraYaw = 0, cameraPitch = 0;
		float cameraSpeed = 2, cameraBoost = 4, cameraSensitivity = 1;
		POINT lastMouse{};
		Entity gameCamera, editorCamera;
		Overlay overlay;
		int dragX = 0, dragY = 0;
		std::map<Id, TransformComponent> dragBefore;
		std::map<Id, Fields> dragAuthored;
		HANDLE compiler = nullptr, compilerLog = nullptr;
		fs::path compilerOutput, compilerTemporary, compilerLogPath, compilerSource, compilerInput;
		std::vector<std::function<void()>> compileQueue;
		std::vector<std::vector<std::string>> pendingCommands;
		Session(App& value, const EditorDesc& config);
		~Session();
		fs::path writable(const std::string& path) const;
		fs::path readable(const std::string& path) const;
		Record& track(Entity entity);
		Record* record(Entity entity);
		Record& addRecord(Record record);
		Record* find(Id id);
		Id selected() const
		{
			return selection.empty() ? 0 : selection.front();
		}
		std::vector<Captured> capture(const std::vector<Id>& ids);
		void restore(const std::vector<Captured>& values);
		void applyAuthored();
		void changed();
		void execute(Change change, bool persistent = true);
		void undo();
		void redo();
		void property(const std::string& component, const std::string& field,
					  const std::string& value);
		void component(const std::string& name, bool add);
		void hide(const std::vector<Id>& ids);
		std::vector<Id> descendants(const std::vector<Id>& roots) const;
		std::string editFolder(const std::string& action, const std::string& key, const std::string& value);
		void moveToFolder(const std::vector<Id>& ids, const std::string& folder);
		void create();
		void erase();
		void duplicate();
		void reparent(const std::vector<Id>& ids, Id parent);
		void rename(const std::string& name);
		void select(Id id, int mode);
		void play();
		void stop();
		bool dirty() const;
		std::string serialize(const std::vector<Id>& ids, const std::string& guid) const;
		void save(const fs::path& path, bool all = false);
		void savePrefab(const fs::path& path);
		void open(const fs::path& path, bool empty);
		void loadDocument(const fs::path& path, bool replace);
		void place(const fs::path& path, float x, float y);
		void compile(const fs::path& path);
		void compileAll();
		void compileAssets(const fs::path& path, bool rebuild = false);
		void log(const std::string& level, const std::string& message);
		std::string logs(uint64_t after) const;
		void readCompilerLog(bool flush);
		void pollCompiler();
		void cancelCompile();
		void setVisible(Id id, bool visible);
		void captureSaved();
		std::string sourceSignature(const fs::path& path) const;
		std::string nodes();
		std::string assetGuid(const fs::path& path);
		fs::path compiledPath(const fs::path& path) const;
		std::string state();
		std::string browse(const fs::path& path, const std::string& search);
		std::string assetProperties(const fs::path& path);
		void editAsset(const fs::path& path, const std::string& key, const std::string& value);
		void fileOperation(const std::string& action, const std::vector<std::string>& args);
		std::string request(const std::vector<std::string>& args);
		void tick(double delta);
		void beforeFrame();
		void beforeRender();
		void initializeOverlay();
		void shutdownOverlay();
		void draw();
		void camera(double delta);
		void matrices();
		Ray ray(float x, float y);
		Vec3 position(Id id) const;
		void model(float* matrix, Entity entity) const;
		Id pick(float x, float y, float* distance = nullptr);
		void pointerDown(int x, int y, bool control);
		void pointerMove(int x, int y);
		void pointerUp(bool cancel = false);
		void focus();
	};
	inline Session* s_session = nullptr;
	inline const SceneComponentSchema* schema(const ReflectType* type)
	{
		if (!type) return nullptr;
		std::string name(type->name);
		const std::string suffix = "Component";
		if (name.ends_with(suffix))
			name.resize(name.size() - suffix.size());
		return getSceneComponentSchema(name.c_str());
	}
	inline bool persistable(const ReflectType* type)
	{
		return type != nullptr;
	}
	inline const ReflectField* field(const ReflectType* type, const std::string& name)
	{
		for (uint32_t ii = 0; ii < type->numFields; ++ii)
			if (type->fields[ii].name == name)
				return &type->fields[ii];
		return nullptr;
	}
	inline Fields fields(const ReflectType* type, const void* object)
	{
		Fields result;
		for (uint32_t ii = 0; ii < type->numFields; ++ii)
			result[type->fields[ii].name] = type->fields[ii].read(object);
		return result;
	}
} // namespace frost::editor
#endif
