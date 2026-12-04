/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "session.h"
#include <device/plugin.h>
#include <graphics/plugin.h>
#include <scene/plugin.h>
#include "../../../examples/helloworld/src/camera.h"
#include "../../../examples/helloworld/src/scene.h"
#include <SDL3/SDL.h>
#include <iostream>
#include <chrono>

namespace
{
	struct TestComponent
	{
		float speed = 5;
		int runtimeCounter = 0;
		std::string label = "Player";
		frost::Vec3 velocity = {0, 0, 0};
		frost::Quaternion orientation = {0, 0, 0, 1};
		frost::Entity target;
		frost::MaterialHandle material;
		frost::TextureHandle texture;
		FROST_REFLECT(TestComponent, speed, label, velocity, orientation, target, material, texture);
	};
	struct TestResource
	{
		bool running = false;
		int counter = 0;
		FROST_REFLECT(TestResource, running);
	};
	WNDPROC s_originalInputProcedure = nullptr;
	LRESULT CALLBACK embeddedInputProcedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
	{
		// Model a host that owns focus notifications instead of forwarding them to SDL.
		if (message == WM_SETFOCUS || message == WM_KILLFOCUS) return 0;
		return CallWindowProc(s_originalInputProcedure, window, message, wparam, lparam);
	}
} // namespace

int main(int argc, char** argv)
{
	using namespace frost;
	using namespace frost::editor;
	DefaultAllocator allocator;
	App app(&allocator);
	try
	{
		app.insertResource<DeviceDesc>(DeviceDesc{"Editor integration tests", 128, 128});
		app.addPlugins<DevicePlugin>();
		GraphicsDesc graphics;
		graphics.type = RendererType::Direct3D11;
		graphics.maxMeshes = argc >= 3 ? 8192 : 128;
		graphics.maxMaterials = argc >= 3 ? 4096 : 128;
		graphics.maxTextures = argc >= 3 ? 4096 : 128;
		app.insertResource<GraphicsDesc>(graphics);
		app.addPlugins<GraphicsPlugin>();
		app.addPlugins<ScenePlugin>();
		app.getWorld().getResourceMut<LocalShadowResource>()->maxPointLights = 4;
		app.getWorld().getResourceMut<LocalShadowResource>()->resolution = 64;
		app.getWorld().getResourceMut<DirectionalShadowResource>()->resolution = 64;
		app.insertResource<TestResource>();
		auto& world = app.getWorld();
		Entity camera =
			world.spawn(TransformComponent{}, CameraComponent{}, TestComponent{}).id();
		Entity light = world.spawn(TransformComponent{}, PointLightComponent{}).id();
		world.getResourceMut<ActiveCameraResource>()->entity = camera;
		if (!app.update())
			throw std::runtime_error("Engine startup failed.");
		ShowWindow(static_cast<HWND>(world.getResource<DisplayResource>()->nativeWindow), SW_HIDE);
		const fs::path root = fs::temp_directory_path() /
							  fs::u8path("frost-editor-tests-" + guidText(generateGuid()));
		fs::create_directories(root / "assets");
		fs::create_directories(root / "runtime");
		const std::string project = utf8(root);
		int checks = 0;
		const auto check = [&](bool value, const char* message)
		{
			if (!value)
				throw std::runtime_error(message);
			++checks;
		};
		{
			check(!field(findReflectType("DirectionalLightComponent"), "atmosphereIndex") &&
				!field(findReflectType("DirectionalLightComponent"), "angularDiameter") &&
				!field(findReflectType("SkyLightComponent"), "texture"), "Retired sky/light dependencies must not appear in reflection");
			check(!field(findReflectType("SkyAtmosphereComponent"), "moonDirection") &&
				!field(findReflectType("SkyAtmosphereComponent"), "sunDirection") &&
				field(findReflectType("SkyAtmosphereComponent"), "rayleighScattering") &&
				field(findReflectType("SkyLightComponent"), "isStatic") &&
				field(findReflectType("DirectionalLightComponent"), "isStatic"),
				"Atmosphere uses physical media and a colocated directional light; lights expose mobility");
		}
		{
			Settings indexed(&allocator);
			for (int i = 0; i < 10000; ++i) indexed.set(("entity" + std::to_string(i) + "/value").c_str(), std::to_string(i).c_str());
			indexed.remove("entity500/value");
			check(indexed.get("entity500/value").isEmpty() && string(indexed.get("entity9999/value")) == "9999",
				"Indexed settings must preserve lookup after section removal and growth");
			indexed.set("entity500/value", "restored"); indexed.set("Entity500/value", "uppercase");
			check(string(indexed.get("entity500/value")) == "restored" && string(indexed.get("Entity500/value")) == "uppercase",
				"Settings sections must remain case sensitive after reinsertion");
			indexed.clear();
			const std::string duplicate = "global = yes\n[section]\nx = first\n[section]\ny = second\n";
			indexed.load(duplicate.data(), uint32_t(duplicate.size()));
			check(string(indexed.get("global")) == "yes" && string(indexed.get("section/x")) == "first" && string(indexed.get("section/y")) == "second",
				"Settings clear and repeated section parsing must retain existing semantics");
		}
		{
			EditorDesc desc;
			desc.projectPath = project.c_str();
			const auto startupPath = root / "assets/level.asset";
			writeText(startupPath, "guid = " + guidText(generateGuid()) + "\ntype = scene\nreflection = true\nentities = OldStartup\n[entities/OldStartup]\ncomponents = TransformComponent\n");
			Session session(app, desc);
			s_session = &session;
			const Entity codeCamera = camera, codeLight = light;
			check(!session.record(codeCamera) && !session.record(codeLight) && session.records.empty(),
				"Code-created entities must not enter the authoring hierarchy");
			check(!world.getResource<SimulationResource>()->running, "Authoring must pause the engine simulation state");
			check(session.scene.empty() && !session.dirty() && session.state().find("\"untitled\":true") != std::string::npos,
				"Editor startup must create a clean untitled scene without opening an asset");
			fs::remove(startupPath);
			session.request({"newScene", ""});
			check(session.scene.empty() && !session.dirty() && session.history.empty(),
				"New Scene must start untitled without requiring a source filename");
			session.scene = root / "assets/scene.asset";
			writeText(session.scene, "guid = " + session.sceneGuid + "\ntype = scene\nreflection = true\nentities = Camera Light\n"
				"[entities/Camera]\ncomponents = TransformComponent CameraComponent TestComponent\n"
				"[entities/Light]\ncomponents = TransformComponent PointLightComponent\n");
			session.loadDocument(session.scene, true);
			for (const auto& [id, item] : session.records)
			{
				if (item.key == "Camera") camera = item.entity;
				if (item.key == "Light") light = item.entity;
			}
			session.gameCamera = camera;
			world.getResourceMut<ActiveCameraResource>()->entity = camera;
			check(camera != codeCamera && light != codeLight && session.records.size() == 2,
				"Only explicitly opened scene entities must be tracked");
			const auto previewState = session.sourceState;
			session.setVisible(session.record(camera)->id, false);
			check(!isVisible(world, camera) && session.sourceState == previewState,
				"Preview visibility must preserve saved authoring state");
			session.setVisible(session.record(camera)->id, true);
			session.captureSaved(); session.hierarchyDirty = true;
			const auto browserRoot = session.browse(root, "");
			check(browserRoot.find("\"name\":\"assets\"") != std::string::npos &&
				  browserRoot.find("\"name\":\"runtime\"") != std::string::npos &&
				  browserRoot.find("Compiled") == std::string::npos,
				  "Browser roots must use the actual source and runtime directory names");
			check(session.browse(root / "assets", "").find("runtime") == std::string::npos,
				  "Runtime must not be inserted as a fake child of the source directory");
			const auto settingsCursor = session.cursor;
			session.request({"cameraSettings", "0.5", "3", "0.75"});
			check(session.cameraSpeed == .5f && session.cameraBoost == 3 &&
				  session.cameraSensitivity == .75f && session.cursor == settingsCursor,
				  "Camera preferences must apply without changing scene history");
			bool badSettings = false;
			try { session.request({"cameraSettings", "nan", "3", "1"}); }
			catch (const std::runtime_error&) { badSettings = true; }
			check(badSettings && session.cameraSpeed == .5f,
				  "Invalid camera preferences must not partially apply");
			writeText(root / "assets/SM_Chair.asset", "guid = " + guidText(generateGuid()) + "\ntype = mesh\n");
			writeText(root / "assets/M_Chair.asset", "guid = " + guidText(generateGuid()) + "\ntype = material\n");
			writeText(root / "assets/makefile", "all:\n");
			session.request({"rescan"});
			const auto meshFilter = session.browse(root, "sm_");
			check(meshFilter.find("assets/SM_Chair.asset") != std::string::npos && meshFilter.find("assets/M_Chair.asset") == std::string::npos,
				  "Asset prefix filtering must be literal and case insensitive");
			check(session.browse(root / "assets", "").find("makefile") == std::string::npos,
				  "The asset browser must hide makefiles");
			writeText(root / "assets/SM_Dining_Chair.asset", "guid = " + guidText(generateGuid()) + "\ntype = mesh\n");
			session.request({"rescan"});
			check(session.browse(root, "dining_chair").find("SM_Dining_Chair.asset") != std::string::npos,
				  "Underscores inside an ordinary name must retain substring matching");
			check(session.browse(root, "m_").find("assets/SM_Chair.asset") == std::string::npos,
				  "Material prefixes must not match inside mesh names");
			fs::remove(root / "assets/SM_Dining_Chair.asset");
			fs::remove(root / "assets/SM_Chair.asset");
			fs::remove(root / "assets/M_Chair.asset");
			const Id actor = session.record(camera)->id, lamp = session.record(light)->id;
			session.selection = {actor};
			check(findReflectType("TestComponent") != nullptr,
				  "Custom reflection registration failed");
			session.property("TestComponent", "label", "A player with UTF-8: \xc3\xa6");
			check(world.get<TestComponent>(camera)->label.find("player") != std::string::npos,
				  "String edit failed");
			session.undo();
			check(world.get<TestComponent>(camera)->label == "Player", "String undo failed");
			session.property("TestComponent", "speed", "9");
			check(session.record(camera)->saved.at("TestComponent").at("speed") == "5",
				"Editing a value must retain its last-saved reference");
			world.getMut<TestComponent>(camera)->runtimeCounter = 7;
			session.undo();
			check(world.get<TestComponent>(camera)->speed == 5 &&
					  world.get<TestComponent>(camera)->runtimeCounter == 7,
				  "Property undo changed unrelated runtime fields");
			session.property("TransformComponent", "position", "1 2 3");
			check(world.get<TransformComponent>(camera)->position.x == 1,
				  "Live transform edit failed");
			session.undo();
			check(world.get<TransformComponent>(camera)->position.x == 0, "Transform undo failed");
			session.redo();
			check(world.get<TransformComponent>(camera)->position.y == 2, "Transform redo failed");
			const auto cursor = session.cursor;
			bool rejected = false;
			try
			{
				session.property("TransformComponent", "position", "nan 0 0");
			}
			catch (const std::runtime_error&)
			{
				rejected = true;
			}
			check(rejected && session.cursor == cursor,
				  "Invalid edits must leave history unchanged");
			session.selection = {actor, lamp};
			session.property("TransformComponent", "scale", "2 2 2");
			check(session.cursor == cursor + 1 &&
					  world.get<TransformComponent>(light)->scale.x == 2,
				  "Multi-edit must be a single command");
			session.undo();
			check(world.get<TransformComponent>(camera)->scale.x == 1 &&
					  world.get<TransformComponent>(light)->scale.x == 1,
				  "Multi-edit undo failed");
			session.selection = {lamp};
			session.duplicate();
			const Id copy = session.selected();
			const Entity copyEntity = session.find(copy)->entity;
			check(copy != lamp && world.get<PointLightComponent>(copyEntity), "Duplicate failed");
			session.erase();
			check(session.find(copy)->hidden, "Delete failed");
			session.undo();
			check(!session.find(copy)->hidden && session.find(copy)->entity == copyEntity &&
					  world.get<PointLightComponent>(copyEntity),
				  "Delete undo must preserve identity and components");
			session.undo();
			check(session.find(copy)->hidden, "Duplicate undo failed");
			session.reparent({lamp}, actor);
			check(world.getParent(light) == camera, "Parenting failed");
			session.undo();
			check(world.getParent(light) == Entity{}, "Parenting undo failed");
			rejected = false;
			try
			{
				session.reparent({actor}, actor);
			}
			catch (const std::runtime_error&)
			{
				rejected = true;
			}
			check(rejected, "Hierarchy cycles must be rejected");
			session.selection = {actor};
			session.component("SkyLightComponent", true);
			check(world.get<SkyLightComponent>(camera), "Add component failed");
			session.undo();
			check(!world.get<SkyLightComponent>(camera), "Add component undo failed");
			session.play();
			world.getMut<TransformComponent>(camera)->position = {90, 90, 90};
			world.getResourceMut<TestResource>()->counter = 100;
			session.selection = {lamp};
			session.property("PointLightComponent", "intensity", "20");
			session.stop();
			check(world.get<TransformComponent>(camera)->position.x == 1,
				  "Stop retained a simulation transform");
			check(world.getResource<TestResource>()->counter == 0,
				  "Stop did not restore complete reflected resource state");
			check(world.get<PointLightComponent>(light)->intensity == 20,
				  "Stop discarded authored changes");
			session.play();
			session.component("PointLightComponent", false);
			session.stop();
			check(!world.get<PointLightComponent>(light), "Stop resurrected a removed component");
			session.undo();
			session.play();
			const Entity temporary = world.spawn(TransformComponent{}).id();
			check(!session.record(temporary) && session.state().find("readOnly") == std::string::npos,
				"Runtime spawns must stay outside authoring and its read-only UI protocol");
			session.stop();
			check(!world.contains(temporary), "Stop must remove entities spawned by simulation");
			session.busy = true;
			session.request({"create"});
			check(session.pendingCommands.size() == 1, "Reentrant mutations were not queued");
			session.busy = false;
			auto queued = std::move(session.pendingCommands);
			session.pendingCommands.clear();
			for (const auto& command : queued)
				session.request(command);
			check(session.selected() != 0, "Queued command was not applied");
			session.undo();
			session.selection = {actor};
			std::vector<uint8_t> image(18 + 16, 0);
			image[2] = 2; image[12] = image[14] = 2; image[16] = 32; image[17] = 0x20;
			for (size_t i = 18; i < image.size(); i += 4) { image[i + 2] = 255; image[i + 3] = 255; }
			writeFile(root / "assets/color.tga", image);
			const auto textureGuid = guidText(generateGuid());
			writeText(root / "assets/color.asset", "guid = " + textureGuid + "\nsource = color.tga\nformat = RGBA8\nmips = false\n");
			session.compile(root / "assets/color.asset");
			while (session.compiler) { Sleep(5); session.pollCompiler(); }
			check(fs::exists(root / "runtime/color.bin"), "Editor texture compilation must retain the cooked .bin output format");
			session.property("TestComponent", "texture", textureGuid);
			session.request({"entityReference", "TestComponent", "target", std::to_string(session.record(light)->id)});
			check(world.get<TestComponent>(camera)->target == light, "Entity picker must resolve scene entities");
			session.request({"entityReference", "TestComponent", "target", "0"});
			check(world.get<TestComponent>(camera)->target == Entity{}, "Entity picker must clear a reference");
			bool codeTargetRejected = false;
			try { session.property("TestComponent", "target", reflect_detail::read(codeLight)); }
			catch (const std::runtime_error&) { codeTargetRejected = true; }
			check(codeTargetRejected, "Entity references must remain within the authored scene");
			session.request({"entityReference", "TestComponent", "target", std::to_string(session.record(light)->id)});
			session.request({"rotationEuler", "TestComponent", "orientation", "25 40 -15"});
			const auto expectedOrientation = fromEuler({toRad(25.0f), toRad(40.0f), toRad(-15.0f)});
			check(std::abs(world.get<TestComponent>(camera)->orientation.w - expectedOrientation.w) < .00001f,
				  "Euler property editing must use Frost's quaternion conversion");
			session.save(session.scene, true);
			const auto snapshot = session.compilerInput;
			const auto savedText = readText(session.scene);
			check(snapshot != session.scene && readText(snapshot) == savedText,
				"Scene compilation must use an isolated source snapshot");
			writeText(session.scene, savedText + "; saved while compiling\n");
			check(readText(snapshot) == savedText && readText(session.scene) != savedText,
				"Saving during compilation must not change or lock the compiler input");
			while (session.compiler)
			{
				Sleep(5);
				session.pollCompiler();
			}
			check(fs::exists(root / "runtime/scene.bin"), "Scene compilation failed");
			check(!fs::exists(snapshot), "Finished compilation must remove its source snapshot");
			{
				auto bytes = readFile(root / "runtime/scene.bin");
				Memory memory{bytes.data(), uint32_t(bytes.size())}; Error validation;
				check(validateSceneAsset(&memory, &validation), "Compiled reflected scene must pass structural validation");
				AssetHeader header; readAssetHeader(&memory, &header, &validation);
				Cursor cursor{bytes.data() + header.payloadOffset, header.payloadSize};
				cursor.read<uint32_t>(); cursor.read<uint32_t>(); cursor.text(); cursor.read<uint16_t>();
				cursor.read<uint32_t>(); cursor.read<uint32_t>(); cursor.text(); cursor.read<uint16_t>(); cursor.text();
				// Corrupt a field length while leaving the outer asset header and payload size valid.
				memSet(bytes.data() + header.payloadOffset + cursor.pos, 0xff, sizeof(uint32_t));
				Error corrupt;
				check(!validateSceneAsset(&memory, &corrupt), "Scene validation must reject field lengths outside their component");
				const auto unrelated = root / "runtime/unloaded-broken.bin";
				header.guid = generateGuid(); writeAssetHeader(bytes.data(), uint32_t(bytes.size()), header, &validation);
				writeFile(unrelated, bytes); session.assets.scan(); session.state();
				check(world.get<TestComponent>(camera) != nullptr, "Unloaded damaged scene metadata must not prevent editing another scene");
				fs::remove(unrelated);
			}
			fs::create_directories(root / "assets/generated");
			const auto nestedScene = root / "assets/generated/scene.asset";
			writeText(nestedScene, readText(session.scene));
			check(session.browse(root / "assets/generated", "").find("scene.asset") != std::string::npos,
				  "Nested offline descriptions must be visible in the asset browser");
			check(session.browse(root, "scene.asset").find("assets/generated/scene.asset") != std::string::npos,
				  "Project search must find nested source descriptions");
			check(session.compiledPath(nestedScene) == root / "runtime/scene.bin",
				  "Recompiling nested imported sources must update their existing runtime binary");
			const auto renamedScene = root / "assets/generated/other.asset";
			writeText(renamedScene, readText(session.scene));
			check(session.compiledPath(renamedScene) == root / "runtime/generated/other.bin",
				  "A new source filename must not overwrite a differently named binary");
			fs::remove(nestedScene);
			fs::remove(renamedScene);
			const auto text = readText(session.scene);
			check(text.find("position = 1 2 3") != std::string::npos &&
					  text.find("90 90 90") == std::string::npos,
				  "Save captured simulation values");
			check(text.find("TestComponent") != std::string::npos,
				  "Custom reflected components must persist in scene source");
			const SceneHandle compiled{session.assets.load(session.sceneGuid, kAssetTypeScene)};
			const auto instanceA = spawnScene(world, compiled, ErrorAssert{});
			const auto instanceB = spawnScene(world, compiled, ErrorAssert{});
			const auto authoredCameraKey = session.find(actor)->key;
			const auto authoredLampKey = session.find(lamp)->key;
			const auto cameraA = findSceneEntity(world, instanceA, authoredCameraKey.c_str());
			const auto cameraB = findSceneEntity(world, instanceB, authoredCameraKey.c_str());
			check(world.get<TestComponent>(cameraA) && world.get<TestComponent>(cameraB),
				  "Standalone scenec must preserve component types registered only by the application");
			check(world.get<TestComponent>(cameraA)->target == findSceneEntity(world, instanceA, authoredLampKey.c_str()) &&
				  world.get<TestComponent>(cameraB)->target == findSceneEntity(world, instanceB, authoredLampKey.c_str()) &&
				  world.get<TestComponent>(cameraA)->target != world.get<TestComponent>(cameraB)->target,
				  "Reflected entity links must resolve inside each spawned scene instance");
			check(world.get<TestComponent>(cameraA)->material.idx == kInvalidHandle &&
				  getGuid(world.get<TestComponent>(cameraA)->texture) == getGuid(world.get<TestComponent>(camera)->texture) &&
				  std::abs(world.get<TestComponent>(cameraA)->orientation.w - expectedOrientation.w) < .00001f,
				  "Reflected asset defaults and quaternion values must survive compilation");
			despawnScene(world, instanceA);
			despawnScene(world, instanceB);
			session.open(session.scene, false);
			check(world.get<TestComponent>(camera) != nullptr,
				  "Source reload erased compiled-in project components");
			check(world.get<TransformComponent>(camera)->position.x == 1,
				  "Scene round trip changed values");
			session.selection = {lamp};
			session.savePrefab(root / "assets/light.asset");
			while (session.compiler)
			{
				Sleep(5);
				session.pollCompiler();
			}
			const auto before = session.records.size();
			session.place(root / "assets/light.asset", 64, 64);
			check(session.records.size() > before, "Prefab placement failed");
			session.undo();
			const fs::path descriptor = root / "assets/material.asset";
			writeText(descriptor, "guid = " + guidText(generateGuid()) +
									  "\ntype = material\nroughness = 0.5\n");
			session.assetProperties(descriptor);
			session.editAsset(descriptor, "roughness", "0.8");
			check(properties(session.documents.at(descriptor).text).at("roughness") == "0.8",
				  "Asset property edit failed");
			session.undo();
			check(properties(session.documents.at(descriptor).text).at("roughness") == "0.5",
				  "Asset property undo failed");
			session.redo();
			writeText(descriptor, session.documents.at(descriptor).text);
			session.documents.at(descriptor).saved = session.documents.at(descriptor).text;
			session.fileOperation("renameAsset",
								  {"renameAsset", utf8(descriptor), "renamed.asset"});
			check(fs::exists(root / "assets/renamed.asset"), "Asset rename failed");
			session.undo();
			session.undo();
			check(properties(session.documents.at(descriptor).text).at("roughness") == "0.5",
				  "Renaming broke older property undo commands");
			session.redo();
			session.fileOperation("deleteAsset", {"deleteAsset", utf8(descriptor)});
			check(!fs::exists(descriptor), "Asset deletion failed");
			session.save(session.scene, true);
			while (session.compiler)
			{
				Sleep(5);
				session.pollCompiler();
			}
			check(!fs::exists(descriptor), "Save All resurrected a deleted asset");
			session.undo();
			session.undo();
			check(fs::exists(descriptor) &&
					  properties(session.documents.at(descriptor).text).at("roughness") == "0.5",
				  "Deleting broke older property undo commands");
			session.fileOperation("newFolder", {"newFolder", utf8(root / "assets"), "Folder"});
			check(fs::exists(root / "assets/Folder"), "Folder creation failed");
			session.undo();
			check(!fs::exists(root / "assets/Folder"), "Folder undo failed");
			rejected = false;
			try
			{
				session.writable(utf8(root / "outside.asset"));
			}
			catch (const std::runtime_error&)
			{
				rejected = true;
			}
			check(rejected, "Authoring escaped the project source directory");
			session.beforeFrame();
			session.draw();
			bgfx::frame();
			check(!session.state().empty(), "Native UI snapshot is empty");

			// Compile a folder with each compiler, including a dependency outside the folder.
			const auto cookFolder = root / "assets/cook";
			fs::create_directories(cookFolder);
			const auto materialGuid = guidText(generateGuid()), meshGuid = guidText(generateGuid()), cookSceneGuid = guidText(generateGuid());
			const std::string triangle = "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nvn 0 0 1\nf 1/1/1 2/2/1 3/3/1\n";
			writeText(cookFolder / "triangle.obj", triangle);
			writeText(cookFolder / "material.asset", "guid = " + materialGuid + "\nbaseColor = 1 1 1 1\nmetallic = 0\nroughness = 1\n[baseColor]\ntexture = " + textureGuid + "\n");
			writeText(cookFolder / "mesh.asset", "guid = " + meshGuid + "\nsource = triangle.obj\ncoordinateSystem = lh-up+y\npackNormal = 1\ntangent = true\ncompress = false\nlod = false\n[materials]\nslot_0 = " + materialGuid + "\n");
			writeText(cookFolder / "scene.asset", "guid = " + cookSceneGuid + "\nentities = Triangle\n[entities/Triangle]\ncomponents = Transform Mesh\n[entities/Triangle/Transform]\nposition = 0 0 0\n[entities/Triangle/Mesh]\nhandle = " + meshGuid + "\nmaterials = " + materialGuid + "\n");
			const auto logCursor = session.nextLogId - 1;
			session.request({"compile", utf8(cookFolder)});
			check(session.compiler && session.compileTotal == 3 && session.compileSkipped == 1,
				  "Folder Compile must queue each missing asset and reuse its existing external texture");
			while (session.compiler) { Sleep(5); session.pollCompiler(); }
			check(session.compileCompleted == 3 && fs::exists(root / "runtime/cook/scene.bin"),
				  "Folder Compile did not publish all compiler results");
			const auto cookedScene = SceneHandle{session.assets.load(cookSceneGuid, kAssetTypeScene)};
			const auto meshCount = world.query<const MeshComponent&>().getCount();
			const auto shadowRevision = world.getResource<LocalShadowResource>()->revision;
			const auto cookedInstance = spawnScene(world, cookedScene, ErrorAssert{});
			check(!world.get<TransformComponent>(cookedInstance),
				"Scene instance roots must not acquire graphics components");
			const auto* cookedMesh = world.get<MeshComponent>(
				findSceneEntity(world, cookedInstance, "Triangle"));
			check(cookedMesh && guidText(getGuid(cookedMesh->handle)) != meshGuid,
				"Scene cooking must replace material overrides with an ordinary mesh asset");
			const auto& variant = session.assets.entries.at(guidText(getGuid(cookedMesh->handle)));
			auto variantBytes = readFile(variant.path);
			Memory variantMemory{variantBytes.data(), uint32_t(variantBytes.size())};
			AssetDependency variantMaterial;
			check(readAssetDependency(&variantMemory, 0, &variantMaterial) &&
				guidText(variantMaterial.guid) == materialGuid &&
				variantMaterial.type == kAssetTypeMaterial,
				"Cooked mesh variants must retain their authored material dependency");
			check(world.getResource<LocalShadowResource>()->revision > shadowRevision,
				"Graphics must invalidate shadows when reflected meshes are inserted");
			check(world.query<const MeshComponent&>().getCount() == meshCount + 1,
				  "A scene compiled from an empty runtime subtree must instantiate geometry");
			const auto insertedRevision = world.getResource<LocalShadowResource>()->revision;
			despawnScene(world, cookedInstance);
			check(world.getResource<LocalShadowResource>()->revision > insertedRevision,
				"Graphics must invalidate shadows when scene meshes are removed");
			const auto past = fs::file_time_type::clock::now() - std::chrono::hours(1);
			fs::last_write_time(root / "runtime/cook/mesh.bin", past);
			session.request({"compile", utf8(cookFolder)});
			check(!session.compiler && session.compileTotal == 0 && session.compileSkipped == 4 &&
				  fs::last_write_time(root / "runtime/cook/mesh.bin") == past,
				  "Compile must leave existing binaries untouched and report skipped work");
			session.request({"recompile", utf8(cookFolder)});
			check(session.compiler && session.compileTotal == 4,
				  "Recompile must force the selected assets and their dependencies");
			while (session.compiler) { Sleep(5); session.pollCompiler(); }
			check(fs::last_write_time(root / "runtime/cook/mesh.bin") > past,
				  "Recompile did not replace the existing binary");
			fs::remove(root / "runtime/cook/material.bin");
			session.request({"compile", utf8(cookFolder / "scene.asset")});
			check(session.compiler && session.compileTotal == 1,
				  "Compiling an existing scene must still build a missing material dependency");
			while (session.compiler) { Sleep(5); session.pollCompiler(); }
			session.request({"compile", utf8(cookFolder / "triangle.obj")});
			check(!session.compiler && session.compileSkipped == 3,
				  "Compiling raw source must locate its description and dependencies");
			const auto compilerOutput = session.request({"logs", std::to_string(logCursor)});
			check(compilerOutput.find("meshc") != std::string::npos && compilerOutput.find("texturec") != std::string::npos &&
				  compilerOutput.find("materialc") != std::string::npos && compilerOutput.find("scenec") != std::string::npos,
				  "Output must identify every compiler used by the build");
			check(session.request({"logs", std::to_string(session.nextLogId - 1)}).find("\"entries\":[]") != std::string::npos,
				  "Output polling must return only entries after its cursor");
			session.request({"rescan"});
			check(session.browse(cookFolder, "material.asset").find("\"stale\":false") != std::string::npos,
				"A freshly compiled asset must not have a rebuild marker");
			session.editAsset(cookFolder / "material.asset", "roughness", "0.4");
			check(session.browse(cookFolder, "material.asset").find("\"stale\":true") != std::string::npos,
				"Unsaved description changes must mark the asset for recompilation");
			session.undo();
			check(session.browse(cookFolder, "material.asset").find("\"stale\":false") != std::string::npos,
				"Undoing a description edit must clear its rebuild marker");
			const auto sceneBeforeCancel = readFile(root / "runtime/cook/scene.bin");
			session.compile(cookFolder / "scene.asset");
			session.compile(cookFolder / "material.asset");
			session.request({"cancelCompile"});
			check(!session.compiler && session.compileQueue.empty() && readFile(root / "runtime/cook/scene.bin") == sceneBeforeCancel,
				"Closing/cancelling compilation must stop the process and queue without publishing partial output");
			check(session.request({"canClose"}).find("\"busy\":false") != std::string::npos,
				"The editor must be closable after compilation cancellation");
			const auto visibilityParent = world.spawn(TransformComponent{}).id();
			world.setParent(light, visibilityParent);
			world.insert(visibilityParent, VisibilityComponent{false});
			check(!isVisible(world, light) && world.get<PointLightComponent>(light),
				"Visibility must inherit from a parent without removing light components");
			world.removeParent(light); world.despawn(visibilityParent);
			session.state(); const auto hierarchyVersion = session.hierarchyVersion;
			session.state();
			check(session.hierarchyVersion == hierarchyVersion, "An unchanged hierarchy must reuse its version");
			const auto previousMesh = readFile(root / "runtime/cook/mesh.bin");
			writeText(cookFolder / "triangle.obj", "invalid mesh\n");
			session.compile(cookFolder / "mesh.asset");
			bool failedCompile = false;
			try { while (session.compiler) { Sleep(5); session.pollCompiler(); } }
			catch (const std::runtime_error&) { failedCompile = true; }
			check(failedCompile && session.compilationFailed && session.compileQueue.empty() &&
				  readFile(root / "runtime/cook/mesh.bin") == previousMesh,
				  "A failed compiler must stop its queue and preserve the previous binary");
			check(session.logs(logCursor).find("Compilation failed") != std::string::npos,
				  "Compiler failures must be visible in Output");
			writeText(cookFolder / "triangle.obj", triangle);
			session.compilationFailed = false;

			// A virtual controller exercises the same SDL sampling as physical hardware.
			SDL_VirtualJoystickDesc virtualDesc;
			SDL_INIT_INTERFACE(&virtualDesc);
			virtualDesc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
			virtualDesc.naxes = SDL_GAMEPAD_AXIS_COUNT;
			virtualDesc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
			virtualDesc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
			virtualDesc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
			virtualDesc.name = "Frost editor input regression controller";
			const auto virtualId = SDL_AttachVirtualJoystick(&virtualDesc);
			check(virtualId != 0, "Virtual controller attachment failed");
			auto* joystick = SDL_OpenJoystick(virtualId);
			check(joystick && SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 32767),
				  "Virtual controller axis setup failed");
			const HWND window = static_cast<HWND>(world.getResource<DisplayResource>()->nativeWindow);
			SDL_HideWindow(static_cast<SDL_Window*>(world.getResource<DisplayResource>()->window));
			s_originalInputProcedure = reinterpret_cast<WNDPROC>(SetWindowLongPtr(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(embeddedInputProcedure)));
			const DWORD foregroundThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
			const DWORD testThread = GetCurrentThreadId();
			const bool attached = foregroundThread != testThread && AttachThreadInput(testThread, foregroundThread, TRUE);
			ShowWindow(window, SW_SHOW);
			SetForegroundWindow(window);
			SetFocus(window);
			if (attached) AttachThreadInput(testThread, foregroundThread, FALSE);
			app.update(.01);
			auto* input = world.getResourceMut<InputResource>();
			check(input->focused && input->gamepad.connected, "Focused controller was not detected");
			int gamepadCount = 0;
			auto* gamepadIds = SDL_GetGamepads(&gamepadCount);
			const bool virtualSelected = gamepadCount > 0 && gamepadIds[0] == virtualId;
			SDL_free(gamepadIds);
			session.gameMode = false;
			session.beforeFrame();
			check(!input->gameInput && input->focused && input->gamepad.connected,
				  "Edit mode must gate gameplay while preserving device input for tools");
			session.gameMode = true;
			session.play();
			// No window focus event occurs between suppression and this next sample.
			app.update(.01);
			session.beforeFrame();
			check(input->gameInput && input->focused && input->gamepad.connected,
				  "Play in game mode must enable gameplay input without refocusing");
			if (virtualSelected)
				check(input->gamepad.leftX > .9f, "Game mode did not receive the virtual stick axis");
			ShowWindow(window, SW_HIDE);
			app.update(.01);
			session.beforeFrame();
			check(!input->focused && input->gamepad.leftX == 0,
				  "Controller movement must stop when the viewport loses focus");
			session.stop();
			SDL_CloseJoystick(joystick);
			SetWindowLongPtr(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(s_originalInputProcedure));
			check(SDL_DetachVirtualJoystick(virtualId), "Virtual controller cleanup failed");
			s_session = nullptr;
		}
		{
			EditorDesc desc;
			desc.projectPath = project.c_str();
			Session fresh(app, desc);
			bool rejected = false;
			try { fresh.save({}); } catch (const std::exception&) { rejected = true; }
			check(rejected, "Saving an untitled scene must require a filename");
			fresh.create();
			fresh.component("TransformComponent", true);
			fresh.component("CameraComponent", true);
			check(fresh.dirty() && fresh.scene.empty(), "New scene edits must remain untitled until saved");
			const auto path = root / "assets/first-save.asset";
			fresh.request({"saveAsPath", utf8(path), "1"});
			while (fresh.compiler) { Sleep(5); fresh.pollCompiler(); }
			check(fs::exists(path) && fresh.scene == path && !fresh.dirty() && !fresh.compilationFailed,
				"First Save As must publish the scene and clear its dirty state");
			fresh.open({}, true);
			check(fresh.scene.empty() && !fresh.dirty() && !world.contains(fresh.gameCamera),
				"New Scene must clear the previous scene path and game camera");
			fresh.open(path, false);
			check(fresh.scene == path && world.get<CameraComponent>(fresh.gameCamera),
				"Explicitly opening a scene must select its authored game camera");
			s_session = nullptr;
		}
		if (argc >= 3)
		{
			EditorDesc pipelineDesc;
			pipelineDesc.projectPath = project.c_str();
			pipelineDesc.offlinePath = argv[1];
			pipelineDesc.runtimePath = argv[2];
			Session pipeline(app, pipelineDesc);
			s_session = &pipeline;
			const bool verifyOutput = argc == 4 && std::string(argv[3]) == "--verify-output";
			if (!verifyOutput) pipeline.compileAll();
			size_t previousRemaining = pipeline.compileQueue.size();
			if (!verifyOutput) std::cout << "Compile All: " << previousRemaining + 1 << " source assets\n" << std::flush;
			while (pipeline.compiler)
			{
				Sleep(5);
				pipeline.pollCompiler();
				if (previousRemaining / 50 != pipeline.compileQueue.size() / 50)
					std::cout << "Remaining assets: " << pipeline.compileQueue.size() << "\n" << std::flush;
				previousRemaining = pipeline.compileQueue.size();
			}
			check(!pipeline.compilationFailed, "Compile All source project failed");
			for (const auto& file : fs::recursive_directory_iterator(pipeline.source))
				if (file.is_regular_file() && file.path().extension() == ".asset")
					check(pipeline.assets.entries.contains(pipeline.assetGuid(file.path())),
						"A source asset is missing from the compiled runtime index");
			for (const auto& [guid, asset] : pipeline.assets.entries)
				if (asset.header.type == kAssetTypeScene)
				{
					const auto scene = SceneHandle{pipeline.assets.load(guid, kAssetTypeScene)};
					const auto beforeMeshes = world.query<const MeshComponent&>().getCount();
					const auto instance = spawnScene(world, scene, ErrorAssert{});
					check(world.query<const MeshComponent&>().getCount() > beforeMeshes,
						"Compiled imported scenes must instantiate their mesh components");
					despawnScene(world, instance);
					std::cout << "Loaded compiled scene: " << utf8(asset.path) << "\n" << std::flush;
				}
			s_session = nullptr;
		}
		app.shutdown();
		std::cout << "Editor integration tests: " << checks
				  << " assertions passed. Temporary assets: " << project << "\n";
		return 0;
	}
	catch (const std::exception& exception)
	{
		s_session = nullptr;
		std::cerr << "Editor integration test failed: " << exception.what() << "\n";
		app.shutdown();
		return 1;
	}
}
