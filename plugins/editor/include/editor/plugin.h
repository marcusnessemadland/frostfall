/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef FROST_PLUGIN_EDITOR_PLUGIN_H_HEADER_GUARD
#define FROST_PLUGIN_EDITOR_PLUGIN_H_HEADER_GUARD
#include "editor.h"
namespace frost
{
	/// Add after the project's device, graphics and scene plugins. Windows only.
	struct EditorPlugin : PluginI
	{
		void build(App& _app) override;
	};
} // namespace frost
#endif
