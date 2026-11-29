/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include "imgui/plugin.h"
#include "imgui_p.h"

namespace frost
{
	void ImGuiPlugin::build(App& _app)
	{
		FROST_PROFILER_SCOPE("imgui::build", 0xffaaaaaa);

		// Resources
		_app.getWorld().initResource<ImGuiDesc>();
		_app.insertResource<ImGuiResource>();

		// Systems
		_app.addSystems(EcsStage::Startup, ImGuiSystem::startup);
		_app.addSystems(EcsStage::PreUpdate, ImGuiSystem::beginFrame);
		_app.addSystems(EcsStage::PostUpdate, ImGuiSystem::render);
		_app.addSystems(EcsStage::PreShutdown, ImGuiSystem::shutdown);
	}

} // namespace frost
