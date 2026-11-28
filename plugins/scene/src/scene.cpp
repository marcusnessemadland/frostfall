/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include <scene/plugin.h>

#include "world.h"

namespace frost
{
	void ScenePlugin::build(App& _app)
	{
		FROST_PROFILER_SCOPE("scene::build", 0xffaaaaaa);
		_app.getWorld().initResource<SceneDesc>();
		_app.addSystems(EcsStage::Startup, WorldSystem::startup);
		_app.addSystems(EcsStage::PreShutdown, WorldSystem::shutdown);
	}
} // namespace frost
