/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef FROST_PLUGIN_EDITOR_H_HEADER_GUARD
#define FROST_PLUGIN_EDITOR_H_HEADER_GUARD
#include <frost/ecs.h>

namespace frost
{
	/// Optional authoring application. All paths may be absolute or relative to projectPath.
	struct EditorDesc
	{
		const char* projectPath = ".";
		const char* offlinePath = "assets";
		const char* runtimePath = "runtime";
		const char* title = "Frostfall Editor";
	};
} // namespace frost
#endif
