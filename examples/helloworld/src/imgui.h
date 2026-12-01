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
		bool visible = true;
		bool preparation = false, gi = false, shadows = false, bloom = false, debug = false, appearance = false;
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
			ImGui::Checkbox("Prevent banding", &_settings.preventBanding);
		}

		static void diffuseGi(frost::World& _world)
		{
			auto& settings = *_world.getResourceMut<frost::GraphicsSettings>();
			ImGui::Checkbox("Enabled", &settings.diffuseGi);
			ImGui::TextUnformatted("Grid bounds and spacing are authored on ProbeVolumeComponent.");
			_world.query<frost::Entity, const frost::ProbeVolumeComponent&>().each(
				[&](frost::Entity _entity, const frost::ProbeVolumeComponent& _volume)
				{
					ImGui::Text("Volume entity %u: %.1f x %.1f x %.1f m", _entity.idx, _volume.size.x, _volume.size.y, _volume.size.z);
					ImGui::Text("Spacing %.2f m, %u rays, history %.3f", _volume.spacing, _volume.rays, _volume.hysteresis);
				});
			ImGui::TextWrapped("Probe quality, intensity and visualization belong to the probe volume. Select its entity in the editor to edit and save them.");
			const auto& stats = *_world.getResource<frost::GraphicsStatsResource>();
			ImGui::Separator();
			ImGui::Text("%u probes, up to %u rays / frame", stats.giProbes, stats.giRays);
			ImGui::Text("Actual grid: %u x %u x %u", stats.giProbeCount[0],
				stats.giProbeCount[1], stats.giProbeCount[2]);
			ImGui::Text("GI storage: %.1f MB", double(stats.giBytes) / (1024.0 * 1024.0));
		}

		static void bvh(frost::World& _world)
		{
			auto& settings = *_world.getResourceMut<frost::GraphicsDebugSettings>();
			ImGui::Checkbox("Display BVH", &settings.bvhDebug);
			ImGui::Checkbox("Mesh BVH", &settings.bvhDebugMesh);
			ImGui::SetItemTooltip("Show the selected mesh's triangle BVH. Otherwise show the scene BVHs.\n"
				"Static scene nodes are blue, dynamic nodes orange, mesh nodes green.");
			if (settings.bvhDebugMesh)
			{
				ImGui::InputInt("Entity (-1: camera ray)", &settings.bvhDebugEntity);
			}
			else
			{
				ImGui::Checkbox("Individual instance bounds", &settings.bvhDebugInstances);
				ImGui::SetItemTooltip("The scene BVH groups mesh instances, with up to four in each leaf.\n"
					"Enable this to inspect each instance's world bounds. Mesh BVHs contain triangles.");
			}
			ImGui::BeginDisabled(!settings.bvhDebugMesh && settings.bvhDebugInstances);
			ImGui::Checkbox("All leaf nodes", &settings.bvhDebugLeaves);
			ImGui::BeginDisabled(settings.bvhDebugLeaves);
			int depth = settings.bvhDebugDepth;
			if (ImGui::SliderInt("Tree depth", &depth, 0, 48)) { settings.bvhDebugDepth = uint8_t(depth); }
			ImGui::EndDisabled();
			ImGui::EndDisabled();
			ImGui::Checkbox("X-ray bounds", &settings.bvhDebugXray);
			const auto& stats = *_world.getResource<frost::GraphicsStatsResource>();
			ImGui::Text("%u bounds drawn", stats.bvhDebugNodes);
			if (settings.bvhDebugMesh && stats.bvhDebugEntity != UINT32_MAX)
			{ ImGui::Text("Selected entity: %u", stats.bvhDebugEntity); }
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

		static void diagnostics(frost::World& _world)
		{
			auto& settings = *_world.getResourceMut<frost::GraphicsDebugSettings>();
			static const char* views[] = { "Lit", "Base color", "Normals", "Roughness", "Metallic", "Ambient visibility", "Emissive", "Linear depth", "Direct diffuse", "Direct specular", "Sky diffuse", "Indirect diffuse", "Light budget", "Shadow budget", "Vertex budget", "Directional shadow atlas", "Point shadow face", "Spot shadow layer", "Diffuse lighting", "Ray hit normals" };
			int view = settings.view;
			if (ImGui::Combo("View", &view, views, frost::GraphicsDebugView::Count)) { settings.view = frost::GraphicsDebugView::Enum(view); }
			if (settings.view >= frost::GraphicsDebugView::LightBudget && settings.view <= frost::GraphicsDebugView::VertexBudget)
			{
				uint32_t* value = settings.view == frost::GraphicsDebugView::LightBudget ? &settings.lightBudget : settings.view == frost::GraphicsDebugView::ShadowBudget ? &settings.shadowBudget : &settings.vertexBudget;
				int limit = int(*value);
				if (ImGui::DragInt("Budget", &limit, 1, 1, 1000000, "%d", ImGuiSliderFlags_AlwaysClamp)) { *value = uint32_t(limit); }
				ImGui::TextWrapped("Green below budget, yellow at budget, red over, magenta over 2x. Light overlap uses numbered tiles; shadow work colors receivers; vertex density includes visible vertex dots.");
				ImGui::TextWrapped(settings.view == frost::GraphicsDebugView::LightBudget ? "Maximum influencing lights per visible pixel."
					: settings.view == frost::GraphicsDebugView::ShadowBudget ? "Shadow texel comparisons at each visible pixel, upper bound including filters, cascade blending, static + dynamic samples. Shadow-map rendering cost is separate."
					: "Smooth projected vertex density over 32px neighborhoods, including seams, instances and occluded geometry. White dots mark visible vertices.");
			}
			if (settings.view == frost::GraphicsDebugView::LinearDepth) { ImGui::DragFloat("Depth range", &settings.depthRange, .1f, .1f, 10000, "%.1f m", ImGuiSliderFlags_AlwaysClamp); }
			if (settings.view >= frost::GraphicsDebugView::DirectionalShadow && settings.view <= frost::GraphicsDebugView::SpotShadow)
			{
				int layer = settings.shadowLayer, face = settings.shadowFace;
				if (ImGui::DragInt("Layer", &layer, 1, 0, 65535, "%d", ImGuiSliderFlags_AlwaysClamp)) { settings.shadowLayer = uint16_t(layer); }
				if (ImGui::SliderInt("Cube face", &face, 0, 5)) { settings.shadowFace = uint8_t(face); }
				ImGui::Checkbox("Static cache", &settings.staticShadows);
			}
			ImGui::SeparatorText("Spatial hierarchy");
			bvh(_world);
		}
		static void update(frost::World& _world)
		{
			const auto& input = *_world.getResource<frost::InputResource>();
			auto& state = *_world.getResourceMut<ImGuiResource>();
			if (input.focused && input.pressed[frost::Key::F1]) { state.visible = !state.visible; }
			if (state.visible && ImGui::BeginMainMenuBar())
			{
				if (ImGui::BeginMenu("Graphics"))
				{
					ImGui::MenuItem("Preparation", nullptr, &state.preparation);
					ImGui::MenuItem("GI", nullptr, &state.gi);
					ImGui::MenuItem("Shadows", nullptr, &state.shadows);
					ImGui::MenuItem("Bloom", nullptr, &state.bloom);
					ImGui::MenuItem("Debug views", nullptr, &state.debug);
					ImGui::EndMenu();
				}
				if (ImGui::BeginMenu("ImGui"))
				{
					ImGui::MenuItem("Appearance", nullptr, &state.appearance);
					ImGui::EndMenu();
				}
				ImGui::EndMainMenuBar();
			}
			if (state.preparation)
			{
				ImGui::SetNextWindowSize(ImVec2(360, 340), ImGuiCond_FirstUseEver);
				if (ImGui::Begin("Graphics: Preparation", &state.preparation))
				{
					graphics(*_world.getResourceMut<frost::GraphicsSettings>());
					const auto& stats = *_world.getResource<frost::GraphicsStatsResource>();
					ImGui::SeparatorText("Submitted geometry");
					ImGui::Text("%u visible / %u meshes, %u draws", stats.visibleMeshes, stats.meshes, stats.geometry.draws);
					ImGui::Text("%llu vertices, %llu triangles", static_cast<unsigned long long>(stats.geometry.vertices), static_cast<unsigned long long>(stats.geometry.triangles));
					ImGui::Text("Spatial update %.2f ms, BVH %.2f ms", stats.spatialUpdateMs, stats.bvhBuildMs + stats.bvhRefitMs);
				}
				ImGui::End();
			}
			if (state.gi)
			{
				ImGui::SetNextWindowSize(ImVec2(430, 280), ImGuiCond_FirstUseEver);
				if (ImGui::Begin("Graphics: GI", &state.gi)) { diffuseGi(_world); }
				ImGui::End();
			}
			if (state.shadows)
			{
				ImGui::SetNextWindowSize(ImVec2(420, 500), ImGuiCond_FirstUseEver);
				if (ImGui::Begin("Graphics: Shadows", &state.shadows))
				{
					if (ImGui::BeginTabBar("Shadows"))
					{
						if (ImGui::BeginTabItem("Directional")) { directionalShadows(_world); ImGui::EndTabItem(); }
						if (ImGui::BeginTabItem("Local")) { localShadows(*_world.getResourceMut<frost::LocalShadowResource>()); ImGui::EndTabItem(); }
						ImGui::EndTabBar();
					}
					const auto& stats = *_world.getResource<frost::GraphicsStatsResource>();
					ImGui::SeparatorText("Shadow rendering");
					ImGui::Text("Directional: %u draws, %llu triangles", stats.shadows.draws, static_cast<unsigned long long>(stats.shadows.triangles));
					ImGui::Text("Local: %u captures, %u draws, %llu triangles", stats.shadowCaptures, stats.localShadows.draws, static_cast<unsigned long long>(stats.localShadows.triangles));
					ImGui::Text("Static rebuilds: %u draws, %llu triangles", stats.cachedLocalShadows.draws, static_cast<unsigned long long>(stats.cachedLocalShadows.triangles));
				}
				ImGui::End();
			}
			if (state.debug)
			{
				ImGui::SetNextWindowSize(ImVec2(450, 470), ImGuiCond_FirstUseEver);
				if (ImGui::Begin("Graphics: Debug views", &state.debug)) { diagnostics(_world); }
				ImGui::End();
			}
			if (state.bloom)
			{
				if (ImGui::Begin("Graphics: Bloom", &state.bloom))
				{
					auto& settings = *_world.getResourceMut<frost::BloomSettings>();
					ImGui::Checkbox("Enabled", &settings.enabled);
					ImGui::BeginDisabled(!settings.enabled);
					ImGui::SliderFloat("Intensity", &settings.intensity, 0.0f, 1.0f, "%.3f");
					ImGui::SliderFloat("Scatter", &settings.scatter, 0.0f, 1.0f, "%.2f");
					ImGui::EndDisabled();
					ImGui::TextWrapped("HDR lens scattering before tone mapping. Higher scatter gives broader halos. Debug views bypass bloom.");
				}
				ImGui::End();
			}
			if (state.appearance)
			{
				if (ImGui::Begin("ImGui: Appearance", &state.appearance)) { imgui(); }
				ImGui::End();
			}
		}
	};

} // namespace

#endif // FROST_EXAMPLE_HELLOWORLD_IMGUI_H_HEADER_GUARD
