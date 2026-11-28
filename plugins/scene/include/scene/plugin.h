/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_SCENE_PLUGIN_H_HEADER_GUARD
#define FROST_PLUGIN_SCENE_PLUGIN_H_HEADER_GUARD

#include "scene.h"

namespace frost
{
	///
	///
	struct SceneDesc
	{
		uint16_t maxScenes = 256;
	};

	///
	///
	struct SceneSettings
	{
		// TODO: What runtime options could we have for scene?
	};

	///
	///
	struct ScenePlugin : PluginI
	{
		virtual void build(App& _app) override;
	};

} // namespace frost

#endif // FROST_PLUGIN_SCENE_PLUGIN_H_HEADER_GUARD
