/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "session.h"
#include <frost/profiler.h>
#include <imgui/imgui.h>
#include <nethost.h>
#include <hostfxr.h>
#include <coreclr_delegates.h>
#include <objbase.h>

namespace frost::editor
{
	static const char* __cdecl request(void* context, const char* text)
	{
		auto& session = *static_cast<Session*>(context);
		try
		{
			session.response = session.request(arguments(text));
		}
		catch (const std::exception& exception)
		{
			session.status = exception.what();
			session.log("error", session.status);
			session.response = "{\"error\":" + quote(exception.what()) + "}";
		}
		return session.response.c_str();
	}
	static uint32_t __cdecl tick(void* context, double delta)
	{
		auto& session = *static_cast<Session*>(context);
		try
		{
			session.tick(delta);
			if (ImGui::GetCurrentContext())
			{
				const ImGuiIO& io = ImGui::GetIO();
				return (io.WantCaptureMouse ? 1u : 0u) | (io.WantCaptureKeyboard ? 2u : 0u);
			}
		}
		catch (const std::exception& exception)
		{
			session.status = exception.what();
			session.log("error", session.status);
		}
		return 0;
	}
	static int runInterface(Session& session)
	{
		const fs::path directory = session.executable / L"editor";
		HMODULE host = LoadLibraryW((directory / L"nethost.dll").c_str());
		if (!host)
			throw std::runtime_error(
				"The editor's nethost.dll is missing. Rebuild the editor UI target.");
		const auto getHostfxr =
			reinterpret_cast<decltype(&get_hostfxr_path)>(GetProcAddress(host, "get_hostfxr_path"));
		wchar_t path[32768];
		size_t size = std::size(path);
		if (!getHostfxr || getHostfxr(path, &size, nullptr) != 0)
			throw std::runtime_error(
				"Install the .NET 10 Windows Desktop Runtime to run the editor.");
		HMODULE library = LoadLibraryW(path);
		if (!library)
			throw std::runtime_error("Unable to load hostfxr.");
		const auto initialize = reinterpret_cast<hostfxr_initialize_for_runtime_config_fn>(
			GetProcAddress(library, "hostfxr_initialize_for_runtime_config"));
		const auto getDelegate = reinterpret_cast<hostfxr_get_runtime_delegate_fn>(
			GetProcAddress(library, "hostfxr_get_runtime_delegate"));
		const auto close =
			reinterpret_cast<hostfxr_close_fn>(GetProcAddress(library, "hostfxr_close"));
		if (!initialize || !getDelegate || !close)
			throw std::runtime_error("The .NET host is missing its hosting API.");
		hostfxr_handle context = nullptr;
		const int result =
			initialize((directory / L"Frost.Editor.runtimeconfig.json").c_str(), nullptr, &context);
		if (result < 0 || !context)
			throw std::runtime_error("Unable to initialize the editor's .NET runtime.");
		load_assembly_and_get_function_pointer_fn load = nullptr;
		const int loaded = getDelegate(context, hdt_load_assembly_and_get_function_pointer,
									   reinterpret_cast<void**>(&load));
		close(context);
		if (loaded < 0 || !load)
			throw std::runtime_error("Unable to load managed editor assemblies.");
		using Entry = int(__cdecl*)(void*);
		Entry entry = nullptr;
		const int bound =
			load((directory / L"Frost.Editor.dll").c_str(), L"Frost.Editor.Entry, Frost.Editor",
				 L"Run", UNMANAGEDCALLERSONLY_METHOD, nullptr, reinterpret_cast<void**>(&entry));
		if (bound < 0 || !entry)
			throw std::runtime_error("Unable to load Frost.Editor.Entry.Run.");
		Bridge bridge{&session, request, tick,
					  session.world.getResource<DisplayResource>()->nativeWindow};
		return entry(&bridge);
	}
	static void beforeFrame()
	{
		if (s_session)
			s_session->beforeFrame();
	}
	static void beforeRender()
	{
		if (s_session)
			s_session->beforeRender();
	}
	static void draw()
	{
		if (s_session)
			s_session->draw();
	}
	static void runner(App& app, void*)
	{
		CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		const EditorDesc desc = *app.getWorld().getResource<EditorDesc>();
		app.getWorld().getResourceMut<SimulationResource>()->running = false;
		if (!app.update())
		{
			CoUninitialize();
			return;
		}
		try
		{
			Session session(app, desc);
			s_session = &session;
			ShowWindow(
				static_cast<HWND>(app.getWorld().getResource<DisplayResource>()->nativeWindow),
				SW_HIDE);
			runInterface(session);
			app.exit();
			s_session = nullptr;
		}
		catch (const std::exception& exception)
		{
			s_session = nullptr;
			MessageBoxA(nullptr, exception.what(), "Frostfall Editor", MB_OK | MB_ICONERROR);
			app.exit();
		}
		CoUninitialize();
	}
} // namespace frost::editor

namespace frost
{
	void EditorPlugin::build(App& app)
	{
		FROST_PROFILER_SCOPE("editor::build", 0xffb080d0);
		app.getWorld().initResource<EditorDesc>();
		app.addSystems(EcsStage::PreUpdate, editor::beforeFrame);
		app.addSystems(EcsStage::Update, editor::beforeRender);
		app.addSystems(EcsStage::PostUpdate, editor::draw);
		app.setRunner(editor::runner);
	}
} // namespace frost
