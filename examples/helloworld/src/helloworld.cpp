/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef HELLOWORLD_CONFIG_EDITOR
#define HELLOWORLD_CONFIG_EDITOR 0//FROST_EDITOR
#endif // HELLOWORLD_CONFIG_EDITOR

// Example
#include "camera.h"
#include "imgui.h"
#include "scene.h"

// Engine
#include <frost/ecs.h>
#include <frost/commandline.h>
#include <frost/os.h>

// Engine plugins
#include <device/plugin.h>
#include <graphics/plugin.h>
#include <imgui/plugin.h>
#include <scene/plugin.h>

#if HELLOWORLD_CONFIG_EDITOR
#include <editor/plugin.h>
#endif

namespace
{
	/// Example plugin.
	///
	struct ExamplePlugin : frost::PluginI
	{
		virtual void build(frost::App& _app) override
		{
			_app.insertResource<ImGuiResource>();
			_app.addSystems(frost::EcsStage::PostStartup, SceneSystem::startup);
			_app.addSystems(frost::EcsStage::PostStartup, CameraSystem::startup);
			_app.addSystems(frost::EcsStage::Update, ImGuiSystem::update);
			_app.addSystems(frost::EcsStage::Update, CameraSystem::update).runIf(frost::simulationRunning);
		}
	};

} // namespace

static const frost::CommandLineOption s_options[] =
{
	{ NULL, "game", 0, NULL, "Run the game without starting the editor." },
	{ 'h',   "help",   0, NULL,       "Display this help and exit." },
	{ NULL,  "renderer", 1, "<renderer>", "Graphics backend: auto, opengl, d3d11, d3d12, vulkan.\n" },
	{ NULL,  "width",  1, "<width>",  "Startup window width.\n"     },
	{ NULL,  "height", 1, "<height>", "Startup window height.\n"    }
};

static void help(const char* _error = NULL)
{
	if (NULL != _error)
	{
		frost::printf("Error:\n%s\n\n", _error);
	}

	frost::printf("helloworld, frost example.\n");

	frost::Error err;
	frost::write(frost::getStdOut(), s_options, FROST_COUNTOF(s_options), &err);
}

int main(int _argc, const char* _argv[])
{
	frost::DefaultAllocator allocator;

	// Parse commands
	frost::CommandLineArgs args(&allocator, _argc, _argv);
	frost::CommandLine cmdLine(args.getArgc(), args.getArgv(), s_options, FROST_COUNTOF(s_options));

	if (cmdLine.hasArg('h', "help") )
	{
		help();
		return frost::kExitFailure;
	}

	uint32_t width = 1280;
	const char* widthArg = cmdLine.findOption("width");
	if (NULL != widthArg)
	{
		frost::fromString(&width, widthArg);
	}

	uint32_t height = 720;
	const char* heightArg = cmdLine.findOption("height");
	if (NULL != heightArg)
	{
		frost::fromString(&height, heightArg);
	}

	frost::RendererType::Enum renderer = frost::RendererType::Count;
	if (const char* name = cmdLine.findOption("renderer"))
	{
		if (0 == frost::strCmp(name, "auto")) { renderer = frost::RendererType::Count; }
		else if (0 == frost::strCmp(name, "opengl")) { renderer = frost::RendererType::OpenGL; }
		else if (0 == frost::strCmp(name, "d3d11")) { renderer = frost::RendererType::Direct3D11; }
		else if (0 == frost::strCmp(name, "d3d12")) { renderer = frost::RendererType::Direct3D12; }
		else if (0 == frost::strCmp(name, "vulkan")) { renderer = frost::RendererType::Vulkan; }
		else { help("Unknown renderer."); return frost::kExitFailure; }
	}

	frost::chdir(FROST_EXAMPLE_PROJECT "/runtime");

	// Run app...
	frost::App app(&allocator);
	{
		app.addPlugins<ExamplePlugin>();

		app.insertResource<frost::DeviceDesc>(
			frost::DeviceDesc{ "Frostfall Engine | Helloworld Example", width, height });
		app.addPlugins<frost::DevicePlugin>();

		app.insertResource<frost::GraphicsDesc>(
			frost::GraphicsDesc{ renderer });
		app.addPlugins<frost::GraphicsPlugin>();
		app.addPlugins<frost::ImGuiPlugin>();

		app.insertResource<frost::SceneDesc>();
		app.addPlugins<frost::ScenePlugin>();
	}

#if HELLOWORLD_CONFIG_EDITOR
    if (!cmdLine.hasArg("game"))
    {
        frost::EditorDesc editor;
        editor.projectPath = FROST_EXAMPLE_PROJECT;
        editor.offlinePath = "offline";
        editor.runtimePath = "runtime";
        app.insertResource<frost::EditorDesc>(editor);
        app.addPlugins<frost::EditorPlugin>();
    }
#endif

	app.run();

	return frost::kExitSuccess;
}
