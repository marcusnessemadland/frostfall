/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef FROST_EXAMPLE_HELLOWORLD_SCENE_H_HEADER_GUARD
#define FROST_EXAMPLE_HELLOWORLD_SCENE_H_HEADER_GUARD
#include <scene/scene.h>
#include "asset.h"
#include "components.h"

namespace
{
	struct SceneSystem
	{
		static void startup(frost::World& world)
		{
			// An authoring host opens source scenes itself. A running game loads the cooked level.
			if (!frost::simulationRunning(world)) return;
			AssetLoader assets(world.getAllocator());
			const auto scene = assets.loadScene("courtyard.bin");
			frost::spawnScene(world, scene, frost::ErrorAssert{});
			frost::release(scene);
		}

	};
}
#endif
