/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include <scene/plugin.h>

#include <frost/profiler.h>
#include <frost/reflection.h>
#include <frost/handlealloc.h>
#include <frost/readerwriter.h>
#include <frost/bufferstorage.h>

#include <set>

namespace frost
{
	struct SceneEntityLink { const ReflectField* field; std::string name; uint32_t index = UINT32_MAX; };
	struct SceneComponentData
	{
		const ReflectType* reflected = NULL;
		std::vector<SceneEntityLink> links;
		void* data = NULL;
	};
	struct SceneEntityData
	{
		char* name = NULL;
		uint32_t parent = UINT32_MAX;
		uint32_t numComponents = 0;
		SceneComponentData* components = NULL;
	};
	struct SceneRef
	{
		Guid guid;
		uint32_t refCount = 0;
		uint32_t numEntities = 0, numDependencies = 0;
		SceneEntityData* entities = NULL;
		SceneDependency* dependencies = NULL;
	};
	struct SceneContext { AllocatorI* allocator; HandleAlloc* handles; SceneRef* refs; };
	static SceneContext* s_sceneContext = NULL;
	static SceneRef* getSceneRef(SceneHandle _handle)
	{
		return NULL != s_sceneContext && _handle.idx < s_sceneContext->handles->getMaxHandles()
			&& s_sceneContext->handles->isValid(_handle.idx) ? &s_sceneContext->refs[_handle.idx] : NULL;
	}
	static void destroyScene(SceneRef& _scene)
	{
		AllocatorI* allocator = s_sceneContext->allocator;
		for (uint32_t ii = 0; ii < _scene.numEntities; ++ii)
		{
			SceneEntityData& entity = _scene.entities[ii];
			for (uint32_t jj = 0; jj < entity.numComponents; ++jj)
			{
				SceneComponentData& component = entity.components[jj];
				if (component.reflected) component.reflected->destroy(component.data);
				component.~SceneComponentData();
			}
			free(allocator, entity.components);
			free(allocator, entity.name);
		}
		for (uint32_t ii = 0; ii < _scene.numDependencies; ++ii) { _scene.dependencies[ii].destroy(_scene.dependencies[ii].handle); }
		free(allocator, _scene.entities);
		free(allocator, _scene.dependencies);
		_scene = {};
	}

	void addRef(SceneHandle _handle) { ++getSceneRef(_handle)->refCount; }
	void release(SceneHandle _handle)
	{
		if (!isValid(_handle)) { return; }
		SceneRef* scene = getSceneRef(_handle);
		if (0 == --scene->refCount)
		{
			destroyScene(*scene);
			s_sceneContext->handles->free(_handle.idx);
		}
	}
	Guid getGuid(SceneHandle _handle)
	{
		const SceneRef* scene = getSceneRef(_handle);
		return NULL != scene ? scene->guid : Guid{};
	}

	static bool readSceneText(MemoryReader& _reader, std::string* _text,
		bool _wide, Error* _err)
	{
		uint32_t length = 0;
		if (_wide) { readHE(&_reader, length, true, _err); }
		else { uint16_t size = 0; readHE(&_reader, size, true, _err); length = size; }
		if (!_err->isOk() || length > uint64_t(_reader.remaining())
			|| length > 16 * 1024 * 1024) { return false; }
		const char* data = reinterpret_cast<const char*>(_reader.getDataPtr());
		if (NULL != std::memchr(data, 0, length)) { return false; }
		if (NULL != _text) { _text->assign(data, length); }
		_reader.seek(length, Whence::Current);
		return true;
	}

	// Validate record boundaries without resolving assets or requiring game component types.
	bool validateSceneAsset(const Memory* memory, Error* error)
	{
		FROST_ERROR_SCOPE(error);
		if (!error->isOk()) return false;
		AssetHeader header;
		if (!readAssetHeader(memory, &header, error)) return false;
		if (header.type != kAssetTypeScene || header.payloadVersion != kSceneVersion) return false;
		MemoryReader reader(static_cast<const uint8_t*>(memory->data) + header.payloadOffset, header.payloadSize);
		uint32_t entities = 0;
		readHE(&reader, entities, true, error);
		if (!error->isOk() || entities > header.payloadSize / 8) return false;
		std::set<std::string> names;
		std::vector<uint32_t> parents;
		for (uint32_t entity = 0; entity < entities; ++entity)
		{
			uint32_t parent = UINT32_MAX;
			readHE(&reader, parent, true, error);
			std::string name;
			if ((parent != UINT32_MAX && (parent >= entities || parent == entity)) || !readSceneText(reader, &name, false, error) || name.empty() || !names.insert(name).second) return false;
			parents.push_back(parent);
			std::set<std::string> types;
			uint16_t components = 0;
			readHE(&reader, components, true, error);
			for (uint16_t i = 0; i < components; ++i)
			{
				uint32_t id = 0, size = 0;
				readHE(&reader, id, true, error); readHE(&reader, size, true, error);
				if (!error->isOk() || size > uint64_t(reader.remaining())) return false;
				MemoryReader component(reader.getDataPtr(), size);
				reader.seek(size, Whence::Current);
				if (id != kSceneReflectedComponent) return false;
				std::string type;
				if (!readSceneText(component, &type, false, error) || type.empty() || !types.insert(type).second) return false;
				uint16_t fields = 0; readHE(&component, fields, true, error);
				std::set<std::string> fieldNames;
				for (uint16_t f = 0; f < fields; ++f)
				{
					std::string field;
					if (!readSceneText(component, &field, false, error) || field.empty() || !fieldNames.insert(field).second || !readSceneText(component, NULL, true, error)) return false;
					uint32_t dependency = UINT32_MAX; readHE(&component, dependency, true, error);
					if (dependency != UINT32_MAX && dependency >= header.dependencyCount) return false;
				}

				if (!error->isOk() || component.remaining() != 0) return false;
			}
		}
		for (uint32_t ii = 0; ii < parents.size(); ++ii)
		{
			uint32_t parent = ii, depth = 0;
			while (parent != UINT32_MAX && depth++ < parents.size()) { parent = parents[parent]; }
			if (parent != UINT32_MAX) return false;
		}
		return error->isOk() && reader.remaining() == 0;
	}

	static bool readReflectedComponent(MemoryReader& reader, SceneRef& scene, SceneComponentData& component, Error* error)
	{
		std::string name;
		if (!readSceneText(reader, &name, false, error)) return false;
		component.reflected = findReflectType(name.c_str());
		if (!component.reflected)
		{
			FROST_ERROR_SET(error, kErrorSceneFormat, "Scene component is not registered in this application.");
			return false;
		}
		component.data = component.reflected->copy(nullptr);
		uint16_t count = 0;
		readHE(&reader, count, true, error);
		std::set<std::string> seen;
		for (uint16_t i = 0; i < count; ++i)
		{
			std::string fieldName, value;
			uint32_t dependency = UINT32_MAX;
			if (!readSceneText(reader, &fieldName, false, error) || !readSceneText(reader, &value, true, error)) return false;
			readHE(&reader, dependency, true, error);
			if (!error->isOk() || !seen.insert(fieldName).second) return false;
			const auto* property = findReflectField(component.reflected, fieldName.c_str());
			if (!property) return false;
			if (property->kind == ReflectKind::Entity)
			{
				if (!property->writeEntity || dependency != UINT32_MAX) return false;
				component.links.push_back({property, value});
			}
			else if (property->kind == ReflectKind::Asset)
			{
				if (!property->writeResolvedAsset) return false;
				if (dependency == UINT32_MAX)
				{
					if (value != "none" && !value.empty()) return false;
					property->writeResolvedAsset(component.data, kInvalidHandle);
				}
				else
				{
					if (dependency >= scene.numDependencies || scene.dependencies[dependency].type != property->assetType) return false;
					property->writeResolvedAsset(component.data, scene.dependencies[dependency].handle);
				}
			}
			else if (dependency != UINT32_MAX || !property->write(component.data, value.c_str())) return false;
		}
		return error->isOk();
	}
	static bool readComponent(MemoryReader& _reader, SceneRef& _scene, SceneComponentData& _component, Error* _err)
	{
		uint32_t id = 0, size = 0;
		readHE(&_reader, id, true, _err);
		readHE(&_reader, size, true, _err);
		if (!_err->isOk() || size > _reader.remaining()) return false;
		if (id != kSceneReflectedComponent) { return false; }
		const int64_t end = _reader.getPos() + size;
		return readReflectedComponent(_reader, _scene, _component, _err)
			&& _reader.getPos() == end;
	}

	static bool readScene(const Memory* _mem, const AssetHeader& _header, SceneRef& _scene, Error* _err)
	{
		MemoryReader reader(static_cast<const uint8_t*>(_mem->data) + _header.payloadOffset, _header.payloadSize);
		uint32_t count = 0;
		readHE(&reader, count, true, _err);
		if (!_err->isOk() || count > reader.remaining() / 8) { return false; }
		_scene.entities = static_cast<SceneEntityData*>(alloc(s_sceneContext->allocator, count * sizeof(SceneEntityData)));
		for (uint32_t ii = 0; ii < count; ++ii) { FROST_PLACEMENT_NEW(&_scene.entities[ii], SceneEntityData)(); }
		_scene.numEntities = count;
		for (uint32_t ii = 0; ii < count; ++ii)
		{
			SceneEntityData& entity = _scene.entities[ii];
			uint16_t length = 0, components = 0;
			readHE(&reader, entity.parent, true, _err);
			readHE(&reader, length, true, _err);
			if (!_err->isOk() || length > reader.remaining() || (entity.parent != UINT32_MAX && entity.parent >= count)) { return false; }
			entity.name = static_cast<char*>(alloc(s_sceneContext->allocator, uint32_t(length) + 1));
			read(&reader, entity.name, length, _err); entity.name[length] = '\0';
			readHE(&reader, components, true, _err);
			if (!_err->isOk() || components > reader.remaining() / 8) { return false; }
			entity.components = static_cast<SceneComponentData*>(alloc(s_sceneContext->allocator, components * sizeof(SceneComponentData)));
			for (uint16_t jj = 0; jj < components; ++jj) { FROST_PLACEMENT_NEW(&entity.components[jj], SceneComponentData)(); }
			entity.numComponents = components;
			for (uint16_t jj = 0; jj < components; ++jj)
			{
				if (!readComponent(reader, _scene, entity.components[jj], _err)) { return false; }
			}
		}
		for (uint32_t ii = 0; ii < count; ++ii)
		{
			for (uint32_t jj = 0; jj < _scene.entities[ii].numComponents; ++jj)
			{
				for (auto& link : _scene.entities[ii].components[jj].links)
				{
					if (link.name.empty() || link.name == "none") { continue; }
					uint32_t target = 0;
					while (target < count && link.name != _scene.entities[target].name) { ++target; }
					if (target == count) { return false; }
					link.index = target;
				}
			}
		}
		return _err->isOk() && reader.remaining() == 0;
	}

	static SceneHandle sceneCreate(const Memory* _mem, const SceneDependency* _dependencies, uint32_t _numDependencies, Error* _err)
	{
		if (!_err->isOk()) { return {}; }
		if (NULL == s_sceneContext)
		{
			FROST_ERROR_SET(_err, kErrorSceneCreate, "Scene creation requires ScenePlugin startup."); return {};
		}
		AssetHeader header;
		if (!validateSceneAsset(_mem, _err))
		{
			FROST_ERROR_SET(_err, kErrorSceneFormat, "Invalid scene asset. Recompile its source.");
			return {};
		}
		readAssetHeader(_mem, &header, _err);
		if (header.type != kAssetTypeScene || header.payloadVersion != kSceneVersion
			|| header.dependencyCount != _numDependencies || (_numDependencies != 0 && NULL == _dependencies))
		{
			FROST_ERROR_SET(_err, kErrorSceneFormat, "Unsupported scene asset or dependency count."); return {};
		}
		SceneRef scene; scene.guid = header.guid;
		scene.dependencies = static_cast<SceneDependency*>(alloc(s_sceneContext->allocator, _numDependencies * sizeof(SceneDependency)));
		for (uint32_t ii = 0; ii < _numDependencies; ++ii)
		{
			AssetDependency dependency;
			if (!readAssetDependency(_mem, ii, &dependency, _err)
				|| dependency.type != _dependencies[ii].type || dependency.guid != _dependencies[ii].guid
				|| _dependencies[ii].handle == kInvalidHandle
				|| NULL == _dependencies[ii].retain || NULL == _dependencies[ii].destroy)
			{
				destroyScene(scene);
				FROST_ERROR_SET(_err, kErrorSceneFormat, "Scene dependency does not match its resolved asset."); return {};
			}
			FROST_PLACEMENT_NEW(&scene.dependencies[ii], SceneDependency)(_dependencies[ii]);
			_dependencies[ii].retain(_dependencies[ii].handle); ++scene.numDependencies;
		}
		if (!readScene(_mem, header, scene, _err))
		{
			destroyScene(scene);
			FROST_ERROR_SET(_err, kErrorSceneFormat, "Invalid scene payload."); return {};
		}
		SceneHandle handle{ s_sceneContext->handles->alloc() };
		if (!isValid(handle))
		{
			destroyScene(scene);
			FROST_ERROR_SET(_err, kErrorSceneCreate, "Scene capacity exhausted."); return {};
		}
		scene.refCount = 1; s_sceneContext->refs[handle.idx] = scene;
		return handle;
	}
	SceneHandle createScene(const Memory* _mem, const SceneDependency* _dependencies, uint32_t _numDependencies, Error* _err)
	{
		FROST_PROFILER_SCOPE("createScene", 0xffbb8866);
		FROST_ERROR_SCOPE(_err);
		const SceneHandle scene = sceneCreate(_mem, _dependencies, _numDependencies, _err);
		release(_mem);
		return scene;
	}
	SceneHandle createScene(const Memory* _mem, Error* _err) { return createScene(_mem, NULL, 0, _err); }

	// Members retain their data even if individually reparented or the root is removed.
	struct SceneMember
	{
		SceneHandle scene;
		explicit SceneMember(SceneHandle _scene) : scene(_scene) { addRef(scene); }
		SceneMember(SceneMember&& _other) : scene(_other.scene) { _other.scene = {}; }
		~SceneMember() { release(scene); }
	};
	struct SceneInstance
	{
		SceneHandle scene;
		AllocatorI* allocator;
		Entity* entities;
		SceneInstance(SceneHandle _scene, AllocatorI* _allocator, Entity* _entities)
			: scene(_scene), allocator(_allocator), entities(_entities) { addRef(scene); }
		SceneInstance(SceneInstance&& _other) : scene(_other.scene), allocator(_other.allocator), entities(_other.entities)
		{
			_other.scene = {}; _other.entities = NULL;
		}
		~SceneInstance() { free(allocator, entities); release(scene); }
	};
	Entity spawnScene(World& _world, SceneHandle _handle, Error* _err)
	{
		FROST_PROFILER_SCOPE("spawnScene", 0xffbb8866);
		FROST_ERROR_SCOPE(_err);
		const SceneRef* scene = getSceneRef(_handle);
		if (!_err->isOk()) { return {}; }
		if (NULL == scene) { FROST_ERROR_SET(_err, kErrorSceneCreate, "Invalid scene handle."); return {}; }
		auto* entities = static_cast<Entity*>(alloc(_world.getAllocator(), sizeof(Entity) * scene->numEntities));
		const Entity root = _world.spawn().id();
		_world.emplace<SceneInstance>(root, _handle, _world.getAllocator(), entities);
		for (uint32_t ii = 0; ii < scene->numEntities; ++ii)
		{
			entities[ii] = _world.spawn().id();
			_world.emplace<SceneMember>(entities[ii], _handle);
		}
		for (uint32_t ii = 0; ii < scene->numEntities; ++ii)
		{
			const SceneEntityData& source = scene->entities[ii];
			for (uint32_t jj = 0; jj < source.numComponents; ++jj)
			{
				const SceneComponentData& component = source.components[jj];
				void* value = component.reflected->copy(component.data);
				for (const auto& link : component.links)
					link.field->writeEntity(value, link.index == UINT32_MAX ? Entity{} : entities[link.index]);
				component.reflected->insert(_world, entities[ii], value);
				component.reflected->destroy(value);
			}
		}
		for (uint32_t ii = 0; ii < scene->numEntities; ++ii)
		{
			const uint32_t parent = scene->entities[ii].parent;
			_world.setParent(entities[ii], parent == UINT32_MAX ? root : entities[parent]);
		}
		return root;
	}
	void despawnScene(World& _world, Entity _root)
	{
		FROST_PROFILER_SCOPE("despawnScene", 0xffbb8866);
		SceneInstance* source = _world.getMut<SceneInstance>(_root);
		if (NULL == source) { return; }
		// Keep ownership local: a reparented member can now be an ancestor of the root.
		SceneInstance instance(frost::move(*source));
		_world.remove<SceneInstance>(_root);
		const uint32_t count = getSceneRef(instance.scene)->numEntities;
		for (uint32_t ii = count; ii > 0; --ii) { _world.despawn(instance.entities[ii - 1]); }
		_world.despawn(_root);
	}
	Entity findSceneEntity(const World& _world, Entity _root, StringView _name)
	{
		const SceneInstance* instance = _world.get<SceneInstance>(_root);
		if (NULL == instance) { return {}; }
		const SceneRef* scene = getSceneRef(instance->scene);
		for (uint32_t ii = 0; ii < scene->numEntities; ++ii)
		{
			if (0 == strCmp(scene->entities[ii].name, _name) && _world.contains(instance->entities[ii])) { return instance->entities[ii]; }
		}
		return {};
	}

	struct WorldSystem
	{
		static void startup(World& _world, ResT<SceneDesc> _desc)
		{
			FROST_PROFILER_SCOPE("WorldSystem::startup", 0xffbb8866);
			AllocatorI* allocator = _world.getAllocator();
			s_sceneContext = static_cast<SceneContext*>(alloc(allocator, sizeof(SceneContext)));
			s_sceneContext->allocator = allocator;
			void* handles = alloc(allocator, sizeof(HandleAlloc) + 2 * _desc->maxScenes * sizeof(uint16_t));
			s_sceneContext->handles = FROST_PLACEMENT_NEW(handles, HandleAlloc)(_desc->maxScenes);
			s_sceneContext->refs = static_cast<SceneRef*>(alloc(allocator, sizeof(SceneRef) * _desc->maxScenes));
			for (uint16_t ii = 0; ii < _desc->maxScenes; ++ii) { FROST_PLACEMENT_NEW(&s_sceneContext->refs[ii], SceneRef)(); }
		}
		static void shutdown(World& _world)
		{
			FROST_PROFILER_SCOPE("WorldSystem::shutdown", 0xffbb8866);
			DynamicStorageT<Entity> roots;
			roots.setAllocator(_world.getAllocator());
			uint32_t count = 0;
			_world.query<Entity, const SceneInstance&>().each([&](Entity _entity, const SceneInstance&)
			{
				roots.setCapacity(count + 1, count); *roots.getPtr(count++) = _entity;
			});
			for (uint32_t ii = 0; ii < count; ++ii) { despawnScene(_world, *roots.getPtr(ii)); }
			count = 0;
			_world.query<Entity, const SceneMember&>().each([&](Entity _entity, const SceneMember&)
			{
				roots.setCapacity(count + 1, count); *roots.getPtr(count++) = _entity;
			});
			for (uint32_t ii = 0; ii < count; ++ii) { _world.despawn(*roots.getPtr(ii)); }
			while (s_sceneContext->handles->getNumHandles() != 0)
			{
				const uint16_t index = s_sceneContext->handles->getHandleAt(0);
				destroyScene(s_sceneContext->refs[index]); s_sceneContext->handles->free(index);
			}
			AllocatorI* allocator = s_sceneContext->allocator;
			destroyHandleAlloc(allocator, s_sceneContext->handles);
			free(allocator, s_sceneContext->refs); free(allocator, s_sceneContext); s_sceneContext = NULL;
		}
	};

	void ScenePlugin::build(App& _app)
	{
		FROST_PROFILER_SCOPE("scene::build", 0xffaaaaaa);
		_app.getWorld().initResource<SceneDesc>();
		_app.addSystems(EcsStage::Startup, WorldSystem::startup);
		_app.addSystems(EcsStage::PreShutdown, WorldSystem::shutdown);
	}
} // namespace frost
