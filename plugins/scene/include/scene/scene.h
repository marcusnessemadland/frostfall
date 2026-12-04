/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_SCENE_H_HEADER_GUARD
#define FROST_PLUGIN_SCENE_H_HEADER_GUARD

#include <frost/asset.h>
#include <frost/ecs.h>
#include <frost/handle.h>
#include <frost/string.h>

namespace frost
{
	FROST_HANDLE(SceneHandle);
	FROST_ERROR_RESULT(kErrorSceneCreate, FROST_MAKEFOURCC('s', 'c', 'n', 'c'));
	FROST_ERROR_RESULT(kErrorSceneFormat, FROST_MAKEFOURCC('s', 'c', 'n', 'f'));
	constexpr uint32_t kAssetTypeScene = FROST_MAKEFOURCC('S', 'C', 'N', 'E');
	constexpr uint32_t kSceneVersion = 6;
	constexpr uint32_t kSceneReflectedComponent = UINT32_MAX;

	/// Resolved dependencies, in the order of the scene asset's dependency table.
	///
	struct SceneDependency
	{
		Guid guid;
		uint32_t type;
		uint16_t handle;
		void (*retain)(uint16_t);
		void (*destroy)(uint16_t);

		template<typename Ty>
		SceneDependency(uint32_t _type, Ty _handle)
			: guid(getGuid(_handle))
			, type(_type)
			, handle(_handle.idx)
			, retain([](uint16_t _idx) { addRef(Ty{ _idx }); })
			, destroy([](uint16_t _idx) { release(Ty{ _idx }); })
		{
		}
	};

	///
	SceneHandle createScene(const Memory* _mem, const SceneDependency* _dependencies,
		uint32_t _numDependencies, Error* _err = ErrorIgnore{});

	///
	SceneHandle createScene(const Memory* _mem, Error* _err = ErrorIgnore{});

	///
	void addRef(SceneHandle _handle);

	///
	void release(SceneHandle _handle);

	///
	Guid getGuid(SceneHandle _handle);

	///
	Entity spawnScene(World& _world, SceneHandle _handle, Error* _err = ErrorIgnore{});

	///
	void despawnScene(World& _world, Entity _root);

	///
	Entity findSceneEntity(const World& _world, Entity _root, StringView _name);

	/// Validate scene records without requiring component registration or resolved assets.
	/// Does not consume _mem.
	///
	bool validateSceneAsset(const Memory* _mem, Error* _err = ErrorIgnore{});

} // namespace frost

#endif // FROST_PLUGIN_SCENE_H_HEADER_GUARD
