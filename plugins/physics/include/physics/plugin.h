/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_PHYSICS_PLUGIN_H_HEADER_GUARD
#define FROST_PLUGIN_PHYSICS_PLUGIN_H_HEADER_GUARD

#include "physics.h"
#include <frost/ecs.h>

namespace frost
{
	struct PhysicsPlugin : PluginI
	{
		void build(App& _app) override;
	};
}
#endif // FROST_PLUGIN_PHYSICS_PLUGIN_H_HEADER_GUARD
