/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_EXAMPLE_HELLOWORLD_IMGUI_H_HEADER_GUARD
#define FROST_EXAMPLE_HELLOWORLD_IMGUI_H_HEADER_GUARD

#include <device/device.h>
#include <graphics/plugin.h>
#include <imgui/plugin.h>

namespace
{
	struct ImGuiResource
	{
		bool visible = false;
	};

	struct ImGuiSystem
	{
		static void graphics(frost::GraphicsSettings& _settings)
		{
			ImGui::Checkbox("Instancing", &_settings.instancing);
			ImGui::Checkbox("Frustum culling", &_settings.frustumCulling);
			ImGui::Checkbox("BVH culling", &_settings.bvhCulling);
			ImGui::Checkbox("LODs", &_settings.lods);
			ImGui::BeginDisabled(!_settings.lods);
			ImGui::DragFloat("LOD pixels", &_settings.lodPixels, 1.0f, 1.0f, 4096.0f,
				"%.0f", ImGuiSliderFlags_AlwaysClamp);
			ImGui::EndDisabled();
			ImGui::Checkbox("Ray query uploads", &_settings.rayQueries);
			ImGui::Checkbox("Ray hit normals", &_settings.rayDebug);
			ImGui::SetItemTooltip("Show compute ray-hit normals. Also enables ray query uploads.");
		}

		static void directionalShadows(frost::World& _world)
		{
			auto& settings = *_world.getResourceMut<frost::DirectionalShadowResource>();
			char light[64];
			frost::snprintf(light, sizeof(light), "Entity %u", settings.light.idx);
			if (ImGui::BeginCombo("Light", settings.light.idx == UINT32_MAX ? "Automatic" : light))
			{
				if (ImGui::Selectable("Auto-select")) { settings.light = {}; }
				_world.query<frost::Entity, const frost::DirectionalLightComponent&>().each(
				[&](frost::Entity _entity, const frost::DirectionalLightComponent&)
				{
					frost::snprintf(light, sizeof(light), "Entity %u", _entity.idx);
					if (ImGui::Selectable(light, settings.light == _entity)) { settings.light = _entity; }
				});
				ImGui::EndCombo();
			}
			int resolution = settings.resolution;
			const int limit = int(frost::min(65535u, bgfx::getCaps()->limits.maxTextureSize) / 4);
			if (ImGui::DragInt("Resolution", &resolution, 16.0f, 16, limit,
				"%d", ImGuiSliderFlags_AlwaysClamp)) { settings.resolution = uint16_t(resolution); }
			ImGui::DragFloat("Distance", &settings.distance, 1.0f, 0.0f, 10000.0f,
				"%.1f m", ImGuiSliderFlags_AlwaysClamp);
			ImGui::SetItemTooltip("Maximum shadow distance. Zero disables directional shadows.");
			ImGui::SliderFloat("Split lambda", &settings.splitLambda, 0.0f, 1.0f);
			ImGui::DragFloat("Caster distance", &settings.casterDistance, 1.0f, 0.0f, 10000.0f,
				"%.1f m", ImGuiSliderFlags_AlwaysClamp);
			ImGui::SetItemTooltip("Upstream caster reach. Zero uses the full scene caster extent.");
			ImGui::DragFloat("Depth bias", &settings.depthBias, 0.001f, 0.0f, 10.0f,
				"%.3f m", ImGuiSliderFlags_AlwaysClamp);
			ImGui::DragFloat("Normal bias", &settings.normalBias, 0.01f, 0.0f, 10.0f,
				"%.2f", ImGuiSliderFlags_AlwaysClamp);
			ImGui::SliderFloat("Cascade blend", &settings.blend, 0.0f, 0.3f);
			ImGui::DragFloat("Filter radius", &settings.filterRadius, 0.1f, 0.0f, 8.0f,
				"%.1f", ImGuiSliderFlags_AlwaysClamp);
		}

		static void localShadows(frost::LocalShadowResource& _settings)
		{
			ImGui::DragFloat("Depth bias", &_settings.depthBias, 0.001f, 0.0f, 10.0f,
				"%.3f m", ImGuiSliderFlags_AlwaysClamp);
			ImGui::DragFloat("Normal bias", &_settings.normalBias, 0.001f, 0.0f, 10.0f,
				"%.3f m", ImGuiSliderFlags_AlwaysClamp);
			ImGui::DragFloat("Near plane", &_settings.nearPlane, 0.001f, 0.001f, 10.0f,
				"%.3f m", ImGuiSliderFlags_AlwaysClamp);
			if (ImGui::Button("Rebuild static caches")) { ++_settings.revision; }
			ImGui::SetItemTooltip("Rebuild static geometry and cached local shadows.");
		}

		static void imgui()
		{
			ImGuiIO& io = ImGui::GetIO();
			ImGui::CheckboxFlags("Keyboard navigation", &io.ConfigFlags, ImGuiConfigFlags_NavEnableKeyboard);
			ImGui::CheckboxFlags("Gamepad navigation", &io.ConfigFlags, ImGuiConfigFlags_NavEnableGamepad);
			ImGui::Checkbox("Software mouse cursor", &io.MouseDrawCursor);
			ImGui::SliderFloat("Font scale", &ImGui::GetStyle().FontScaleMain, 0.5f, 3.0f);
			ImGui::Separator();
			if (ImGui::MenuItem("Dark theme")) { ImGui::StyleColorsDark(); }
			if (ImGui::MenuItem("Light theme")) { ImGui::StyleColorsLight(); }
			if (ImGui::MenuItem("Classic theme")) { ImGui::StyleColorsClassic(); }
		}

		static void update(frost::World& _world)
		{
			const auto& input = *_world.getResource<frost::InputResource>();
			auto& state = *_world.getResourceMut<ImGuiResource>();
			if (input.focused && input.pressed[frost::Key::F1]) { state.visible = !state.visible; }
			if (!state.visible || !ImGui::BeginMainMenuBar()) { return; }
			if (ImGui::BeginMenu("Graphics"))
			{
				graphics(*_world.getResourceMut<frost::GraphicsSettings>());
				ImGui::Checkbox("Prevent banding",
					&_world.getResourceMut<frost::GraphicsDesc>()->preventBanding);
				ImGui::Separator();
				if (ImGui::BeginMenu("Directional shadows"))
				{
					directionalShadows(_world);
					ImGui::EndMenu();
				}
				if (ImGui::BeginMenu("Local shadows"))
				{
					localShadows(*_world.getResourceMut<frost::LocalShadowResource>());
					ImGui::EndMenu();
				}
				ImGui::BeginDisabled();
				ImGui::Checkbox("Ambient occlusion (planned)",
					&_world.getResourceMut<frost::AmbientOcclusionResource>()->enabled);
				ImGui::EndDisabled();
				ImGui::SetItemTooltip("SSAO is not implemented yet.");
				ImGui::EndMenu();
			}
			if (ImGui::BeginMenu("Device"))
			{
				ImGui::TextDisabled("No runtime settings.");
				ImGui::EndMenu();
			}
			if (ImGui::BeginMenu("Scene"))
			{
				ImGui::TextDisabled("No runtime settings.");
				ImGui::EndMenu();
			}
			if (ImGui::BeginMenu("ImGui"))
			{
				imgui();
				ImGui::EndMenu();
			}
			if (ImGui::MenuItem("Hide menu (F1)")) { state.visible = false; }
			ImGui::EndMainMenuBar();
		}
	};

} // namespace

#endif // FROST_EXAMPLE_HELLOWORLD_IMGUI_H_HEADER_GUARD
