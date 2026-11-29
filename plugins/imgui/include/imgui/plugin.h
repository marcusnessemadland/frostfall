/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_IMGUI_PLUGIN_H_HEADER_GUARD
#define FROST_PLUGIN_IMGUI_PLUGIN_H_HEADER_GUARD

#include "imgui.h"
#include <frost/ecs.h>

namespace frost
{
	/// Const ImGui configuration read on startup.
	struct ImGuiDesc
	{
		float fontSize = 18.0f;
		uint16_t view = UINT16_MAX; //!< Default: the last available bgfx view, after scene rendering.
	};

	/// Creates the ImGui context, connects device input and submits UI through bgfx.
	///
	/// @remark Add after DevicePlugin and GraphicsPlugin. Build UI in Update systems.
	/// @remark Insert ImGuiDesc before adding the plugin to override its defaults.
	/// @remark Creates no application UI. ImGui::GetIO() exposes input capture flags.
	struct ImGuiPlugin : PluginI
	{
		virtual void build(App& _app) override;
	};

} // namespace frost

#endif // FROST_PLUGIN_IMGUI_PLUGIN_H_HEADER_GUARD
