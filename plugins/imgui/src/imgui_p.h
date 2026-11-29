/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_IMGUI_P_H_HEADER_GUARD
#define FROST_PLUGIN_IMGUI_P_H_HEADER_GUARD

#include <device/device.h>
#include <frost/math.h>
#include <frost/profiler.h>
#include <bgfx/embedded_shader.h>
#include <SDL3/SDL.h>

#include "vs_ocornut_imgui.bin.h"
#include "fs_imgui.bin.h"

namespace frost
{
	static const bgfx::EmbeddedShader s_imguiShaders[] = {
		BGFX_EMBEDDED_SHADER(vs_ocornut_imgui), BGFX_EMBEDDED_SHADER(fs_imgui),
		BGFX_EMBEDDED_SHADER_END()
	};

	struct ImGuiResource
	{
		ImGuiContext* context = NULL;
		SDL_Window* window = NULL;
		SDL_Cursor* cursors[ImGuiMouseCursor_COUNT] = {};
		char* clipboard = NULL;
		ImGuiKey keys[Key::Count] = {};
		bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
		bgfx::VertexLayout layout;
		bgfx::ViewId view = 0;
		bool frame = false;
	};

	static bgfx::TextureHandle imguiTextureHandle(ImTextureID _texture)
	{
		return { uint16_t(_texture - 1) };
	}

	static void updateImGuiTexture(ImTextureData& _texture)
	{
		if (_texture.Status == ImTextureStatus_WantDestroy)
		{
			const auto handle = imguiTextureHandle(_texture.GetTexID());
			if (bgfx::isValid(handle)) { bgfx::destroy(handle); }
			_texture.SetTexID(ImTextureID_Invalid);
			_texture.SetStatus(ImTextureStatus_Destroyed);
			return;
		}
		const bool create = _texture.Status == ImTextureStatus_WantCreate;
		if (!create && _texture.Status != ImTextureStatus_WantUpdates) { return; }
		if (create)
		{
			const auto handle = bgfx::createTexture2D(uint16_t(_texture.Width), uint16_t(_texture.Height),
				false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_SRGB);
			FROST_ASSERT(bgfx::isValid(handle), "Failed to create ImGui texture.");
			if (!bgfx::isValid(handle)) { return; }
			bgfx::setName(handle, "ImGui atlas");
			_texture.SetTexID(imguiTexture(handle));
		}
		const auto upload = [&](const ImTextureRect& _rect)
		{
			const bgfx::Memory* memory = bgfx::alloc(uint32_t(_rect.w) * _rect.h * 4);
			for (uint32_t row = 0; row < _rect.h; ++row)
			{
				const auto* source = static_cast<const uint8_t*>(_texture.GetPixelsAt(_rect.x, _rect.y + int(row)));
				uint8_t* destination = memory->data + row * _rect.w * 4;
				if (_texture.Format == ImTextureFormat_RGBA32) { memCopy(destination, source, uint32_t(_rect.w) * 4); }
				else
				{
					for (uint32_t column = 0; column < _rect.w; ++column)
					{
						destination[column * 4] = destination[column * 4 + 1] = destination[column * 4 + 2] = 255;
						destination[column * 4 + 3] = source[column];
					}
				}
			}
			bgfx::updateTexture2D(imguiTextureHandle(_texture.GetTexID()), 0, 0,
				_rect.x, _rect.y, _rect.w, _rect.h, memory);
		};
		if (create) { upload({ 0, 0, uint16_t(_texture.Width), uint16_t(_texture.Height) }); }
		else { for (const ImTextureRect& rect : _texture.Updates) { upload(rect); } }
		_texture.SetStatus(ImTextureStatus_OK);
	}

	static void setupImGuiView(const ImGuiResource& _state, const ImDrawData& _data)
	{
		float projection[16];
		mtxOrtho(projection, _data.DisplayPos.x, _data.DisplayPos.x + _data.DisplaySize.x,
			_data.DisplayPos.y + _data.DisplaySize.y, _data.DisplayPos.y,
			0.0f, 1.0f, 0.0f, bgfx::getCaps()->homogeneousDepth);
		bgfx::setViewTransform(_state.view, NULL, projection);
		bgfx::setViewFrameBuffer(_state.view, BGFX_INVALID_HANDLE);
		bgfx::setViewClear(_state.view, BGFX_CLEAR_NONE);
		bgfx::setViewMode(_state.view, bgfx::ViewMode::Sequential);
		bgfx::setViewRect(_state.view, 0, 0,
			uint16_t(min(65535.0f, _data.DisplaySize.x * _data.FramebufferScale.x)),
			uint16_t(min(65535.0f, _data.DisplaySize.y * _data.FramebufferScale.y)));
	}

	static void renderImGui(const ImGuiResource& _state, ImDrawData& _data)
	{
		if (NULL != _data.Textures)
		{ for (ImTextureData* texture : *_data.Textures) { updateImGuiTexture(*texture); } }
		const float width = _data.DisplaySize.x * _data.FramebufferScale.x;
		const float height = _data.DisplaySize.y * _data.FramebufferScale.y;
		if (width <= 0.0f || height <= 0.0f || 0 == _data.CmdListsCount) { return; }
		setupImGuiView(_state, _data);
		for (const ImDrawList* list : _data.CmdLists)
		{
			const uint32_t vertices = uint32_t(list->VtxBuffer.Size), indices = uint32_t(list->IdxBuffer.Size);
			if (vertices != bgfx::getAvailTransientVertexBuffer(vertices, _state.layout) ||
				indices != bgfx::getAvailTransientIndexBuffer(indices, sizeof(ImDrawIdx) == 4)) { break; }
			bgfx::TransientVertexBuffer vertexBuffer;
			bgfx::TransientIndexBuffer indexBuffer;
			if (0 != vertices)
			{
				bgfx::allocTransientVertexBuffer(&vertexBuffer, vertices, _state.layout);
				memCopy(vertexBuffer.data, list->VtxBuffer.Data, vertices * sizeof(ImDrawVert));
			}
			if (0 != indices)
			{
				bgfx::allocTransientIndexBuffer(&indexBuffer, indices, sizeof(ImDrawIdx) == 4);
				memCopy(indexBuffer.data, list->IdxBuffer.Data, indices * sizeof(ImDrawIdx));
			}
			for (const ImDrawCmd& command : list->CmdBuffer)
			{
				if (NULL != command.UserCallback)
				{
					if (command.UserCallback == ImDrawCallback_ResetRenderState) { setupImGuiView(_state, _data); }
					else { command.UserCallback(list, &command); }
					continue;
				}
				if (0 == command.ElemCount) { continue; }
				const float x = max(0.0f, (command.ClipRect.x - _data.DisplayPos.x) * _data.FramebufferScale.x);
				const float y = max(0.0f, (command.ClipRect.y - _data.DisplayPos.y) * _data.FramebufferScale.y);
				const float right = min(width, (command.ClipRect.z - _data.DisplayPos.x) * _data.FramebufferScale.x);
				const float bottom = min(height, (command.ClipRect.w - _data.DisplayPos.y) * _data.FramebufferScale.y);
				if (right <= x || bottom <= y) { continue; }
				bgfx::setScissor(uint16_t(x), uint16_t(y), uint16_t(right - x), uint16_t(bottom - y));
				bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_MSAA | BGFX_STATE_BLEND_ALPHA);
				bgfx::setTexture(0, _state.sampler, imguiTextureHandle(command.GetTexID()));
				bgfx::setVertexBuffer(0, &vertexBuffer, command.VtxOffset, vertices - command.VtxOffset);
				bgfx::setIndexBuffer(&indexBuffer, command.IdxOffset, command.ElemCount);
				bgfx::submit(_state.view, _state.program);
			}
		}
	}

	static void mapImGuiKeys(ImGuiResource& _state)
	{
		for (uint32_t ii = 0; ii < 26; ++ii) { _state.keys[Key::A + ii] = ImGuiKey(ImGuiKey_A + ii); }
		for (uint32_t ii = 0; ii < 9; ++ii)
		{
			_state.keys[Key::Num1 + ii] = ImGuiKey(ImGuiKey_1 + ii);
			_state.keys[Key::Keypad1 + ii] = ImGuiKey(ImGuiKey_Keypad1 + ii);
		}
		for (uint32_t ii = 0; ii < 12; ++ii)
		{
			_state.keys[Key::F1 + ii] = ImGuiKey(ImGuiKey_F1 + ii);
			_state.keys[Key::F13 + ii] = ImGuiKey(ImGuiKey_F13 + ii);
		}
		static const struct { Key::Enum key; ImGuiKey imgui; } keys[] = {
			{ Key::Num0, ImGuiKey_0 }, { Key::Keypad0, ImGuiKey_Keypad0 },
			{ Key::Enter, ImGuiKey_Enter },
			{ Key::Escape, ImGuiKey_Escape },
			{ Key::Backspace, ImGuiKey_Backspace },
			{ Key::Tab, ImGuiKey_Tab }, { Key::Space, ImGuiKey_Space }, { Key::Minus, ImGuiKey_Minus },
			{ Key::Equals, ImGuiKey_Equal },
			{ Key::LeftBracket, ImGuiKey_LeftBracket },
			{ Key::RightBracket, ImGuiKey_RightBracket },
			{ Key::Backslash, ImGuiKey_Backslash },
			{ Key::Semicolon, ImGuiKey_Semicolon },
			{ Key::Apostrophe, ImGuiKey_Apostrophe },
			{ Key::Grave, ImGuiKey_GraveAccent },
			{ Key::Comma, ImGuiKey_Comma },
			{ Key::Period, ImGuiKey_Period },
			{ Key::Slash, ImGuiKey_Slash },
			{ Key::CapsLock, ImGuiKey_CapsLock },
			{ Key::PrintScreen, ImGuiKey_PrintScreen },
			{ Key::ScrollLock, ImGuiKey_ScrollLock },
			{ Key::Pause, ImGuiKey_Pause },
			{ Key::Insert, ImGuiKey_Insert },
			{ Key::Home, ImGuiKey_Home }, { Key::PageUp, ImGuiKey_PageUp }, { Key::Delete, ImGuiKey_Delete },
			{ Key::End, ImGuiKey_End },
			{ Key::PageDown, ImGuiKey_PageDown },
			{ Key::Right, ImGuiKey_RightArrow },
			{ Key::Left, ImGuiKey_LeftArrow },
			{ Key::Down, ImGuiKey_DownArrow },
			{ Key::Up, ImGuiKey_UpArrow },
			{ Key::NumLock, ImGuiKey_NumLock }, { Key::KeypadDivide, ImGuiKey_KeypadDivide },
			{ Key::KeypadMultiply, ImGuiKey_KeypadMultiply }, { Key::KeypadMinus, ImGuiKey_KeypadSubtract },
			{ Key::KeypadPlus, ImGuiKey_KeypadAdd }, { Key::KeypadEnter, ImGuiKey_KeypadEnter },
			{ Key::KeypadPeriod, ImGuiKey_KeypadDecimal }, { Key::KeypadEquals, ImGuiKey_KeypadEqual },
			{ Key::Application, ImGuiKey_Menu },
			{ Key::LeftControl, ImGuiKey_LeftCtrl },
			{ Key::RightControl, ImGuiKey_RightCtrl },
			{ Key::LeftShift, ImGuiKey_LeftShift }, { Key::RightShift, ImGuiKey_RightShift },
			{ Key::LeftAlt, ImGuiKey_LeftAlt }, { Key::RightAlt, ImGuiKey_RightAlt },
			{ Key::LeftSuper, ImGuiKey_LeftSuper }, { Key::RightSuper, ImGuiKey_RightSuper },
			{ Key::BrowserBack, ImGuiKey_AppBack }, { Key::BrowserForward, ImGuiKey_AppForward }
		};
		for (const auto& key : keys) { _state.keys[key.key] = key.imgui; }
	}

	static void updateImGuiInput(const ImGuiResource& _state, const InputResource& _input)
	{
		ImGuiIO& io = ImGui::GetIO();
		io.AddFocusEvent(_input.focused);
		io.AddKeyEvent(ImGuiMod_Ctrl, _input.focused &&
			(_input.keys[Key::LeftControl] || _input.keys[Key::RightControl]));
		io.AddKeyEvent(ImGuiMod_Shift, _input.focused &&
			(_input.keys[Key::LeftShift] || _input.keys[Key::RightShift]));
		io.AddKeyEvent(ImGuiMod_Alt, _input.focused &&
			(_input.keys[Key::LeftAlt] || _input.keys[Key::RightAlt]));
		io.AddKeyEvent(ImGuiMod_Super, _input.focused &&
			(_input.keys[Key::LeftSuper] || _input.keys[Key::RightSuper]));
		for (uint32_t ii = 0; ii < Key::Count; ++ii)
		{
			if (_state.keys[ii] == ImGuiKey_None) { continue; }
			const bool down = _input.focused && _input.keys[ii];
			if (_input.focused && (down ? _input.released[ii] : _input.pressed[ii]))
			{
				io.AddKeyEvent(_state.keys[ii], !down);
			}
			io.AddKeyEvent(_state.keys[ii], down);
		}
		io.AddMousePosEvent(_input.focused ? float(_input.mouseX) : -kFloatLargest,
			_input.focused ? float(_input.mouseY) : -kFloatLargest);
		const uint32_t buttons[] = {
			MouseButton::Left, MouseButton::Right, MouseButton::Middle,
			MouseButton::Extra1, MouseButton::Extra2
		};
		for (uint32_t ii = 0; ii < FROST_COUNTOF(buttons); ++ii)
		{
			const bool down = _input.focused && 0 != (_input.mouseButtons & buttons[ii]);
			const uint32_t transitions = down ? _input.mouseReleased : _input.mousePressed;
			if (_input.focused && 0 != (transitions & buttons[ii]))
			{
				io.AddMouseButtonEvent(int(ii), !down);
			}
			io.AddMouseButtonEvent(int(ii), down);
		}
		if (_input.focused)
		{
			io.AddMouseWheelEvent(-_input.wheelX, _input.wheelY);
			io.AddInputCharactersUTF8(_input.text.c_str());
		}
		const GamepadState& gamepad = _input.gamepad;
		if (gamepad.connected) { io.BackendFlags |= ImGuiBackendFlags_HasGamepad; }
		else { io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad; }
		static const struct { GamepadButton::Enum button; ImGuiKey key; } gamepadKeys[] = {
			{ GamepadButton::Start, ImGuiKey_GamepadStart }, { GamepadButton::Back, ImGuiKey_GamepadBack },
			{ GamepadButton::South, ImGuiKey_GamepadFaceDown },
			{ GamepadButton::East, ImGuiKey_GamepadFaceRight },
			{ GamepadButton::West, ImGuiKey_GamepadFaceLeft },
			{ GamepadButton::North, ImGuiKey_GamepadFaceUp },
			{ GamepadButton::DpadUp, ImGuiKey_GamepadDpadUp },
			{ GamepadButton::DpadDown, ImGuiKey_GamepadDpadDown },
			{ GamepadButton::DpadLeft, ImGuiKey_GamepadDpadLeft },
			{ GamepadButton::DpadRight, ImGuiKey_GamepadDpadRight },
			{ GamepadButton::LeftShoulder, ImGuiKey_GamepadL1 },
			{ GamepadButton::RightShoulder, ImGuiKey_GamepadR1 },
			{ GamepadButton::LeftStick, ImGuiKey_GamepadL3 },
			{ GamepadButton::RightStick, ImGuiKey_GamepadR3 }
		};
		for (const auto& key : gamepadKeys)
		{
			io.AddKeyEvent(key.key, _input.focused && gamepad.connected && gamepad.buttons[key.button]);
		}
		const auto axis = [&](ImGuiKey _key, float _value)
		{
			const float value = _input.focused && gamepad.connected ? clamp(_value, 0.0f, 1.0f) : 0.0f;
			io.AddKeyAnalogEvent(_key, value > 0.1f, value);
		};
		axis(ImGuiKey_GamepadL2, gamepad.leftTrigger); axis(ImGuiKey_GamepadR2, gamepad.rightTrigger);
		axis(ImGuiKey_GamepadLStickLeft, -gamepad.leftX); axis(ImGuiKey_GamepadLStickRight, gamepad.leftX);
		axis(ImGuiKey_GamepadLStickUp, -gamepad.leftY); axis(ImGuiKey_GamepadLStickDown, gamepad.leftY);
		axis(ImGuiKey_GamepadRStickLeft, -gamepad.rightX); axis(ImGuiKey_GamepadRStickRight, gamepad.rightX);
		axis(ImGuiKey_GamepadRStickUp, -gamepad.rightY); axis(ImGuiKey_GamepadRStickDown, gamepad.rightY);
	}

	struct ImGuiSystem
	{
		static void startup(ResT<DisplayResource> _display, ResT<ImGuiDesc> _desc, ResMutT<ImGuiResource> _resource)
		{
			FROST_PROFILER_SCOPE("ImGuiSystem::startup", 0xffaa88cc);
			IMGUI_CHECKVERSION();
			ImGuiResource& state = *_resource;
			state.context = ImGui::CreateContext();
			state.window = static_cast<SDL_Window*>(_display->window);
			const uint16_t maxViews = bgfx::getCaps()->limits.maxViews;
			state.view = _desc->view == UINT16_MAX ? maxViews - 1 : _desc->view;
			FROST_ASSERT(state.view < maxViews, "ImGui view exceeds the renderer view limit.");
			ImGuiIO& io = ImGui::GetIO();
			io.IniFilename = NULL;
			io.BackendPlatformName = "frost_device";
			io.BackendRendererName = "frost_bgfx";
			io.BackendPlatformUserData = io.BackendRendererUserData = &state;
			io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures;
			io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
			ImFontConfig font;
			font.SizePixels = max(1.0f, _desc->fontSize);
			io.Fonts->AddFontDefault(&font);
			ImGui::StyleColorsDark();
			ImGui::GetMainViewport()->PlatformHandle = state.window;
			ImGui::GetMainViewport()->PlatformHandleRaw = _display->nativeWindow;
			ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
			platform.Renderer_TextureMaxWidth = platform.Renderer_TextureMaxHeight =
				bgfx::getCaps()->limits.maxTextureSize;
			platform.Platform_ClipboardUserData = platform.Platform_ImeUserData = &state;
			platform.Platform_GetClipboardTextFn = [](ImGuiContext*) -> const char*
			{
				auto& state = *static_cast<ImGuiResource*>(ImGui::GetPlatformIO().Platform_ClipboardUserData);
				SDL_free(state.clipboard); state.clipboard = SDL_GetClipboardText();
				return state.clipboard;
			};
			platform.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* _text)
			{
				SDL_SetClipboardText(_text);
			};
			platform.Platform_SetImeDataFn = [](ImGuiContext*, ImGuiViewport*, ImGuiPlatformImeData* _data)
			{
				auto& state = *static_cast<ImGuiResource*>(ImGui::GetPlatformIO().Platform_ImeUserData);
				if (_data->WantTextInput && !SDL_TextInputActive(state.window)) { SDL_StartTextInput(state.window); }
				else if (!_data->WantTextInput && SDL_TextInputActive(state.window)) { SDL_StopTextInput(state.window); }
				if (_data->WantVisible)
				{
					const SDL_Rect area = { int(_data->InputPos.x), int(_data->InputPos.y), 1, int(_data->InputLineHeight) };
					SDL_SetTextInputArea(state.window, &area, 0);
				}
			};
			static const SDL_SystemCursor cursors[] = {
				SDL_SYSTEM_CURSOR_DEFAULT, SDL_SYSTEM_CURSOR_TEXT, SDL_SYSTEM_CURSOR_MOVE,
				SDL_SYSTEM_CURSOR_NS_RESIZE, SDL_SYSTEM_CURSOR_EW_RESIZE, SDL_SYSTEM_CURSOR_NESW_RESIZE,
				SDL_SYSTEM_CURSOR_NWSE_RESIZE, SDL_SYSTEM_CURSOR_POINTER, SDL_SYSTEM_CURSOR_WAIT,
				SDL_SYSTEM_CURSOR_PROGRESS, SDL_SYSTEM_CURSOR_NOT_ALLOWED
			};
			static_assert(FROST_COUNTOF(cursors) == ImGuiMouseCursor_COUNT);
			for (uint32_t ii = 0; ii < FROST_COUNTOF(cursors); ++ii)
			{
				state.cursors[ii] = SDL_CreateSystemCursor(cursors[ii]);
			}
			if (NULL != state.cursors[ImGuiMouseCursor_Arrow])
			{
				io.BackendFlags |= ImGuiBackendFlags_HasMouseCursors;
			}
			mapImGuiKeys(state);
			state.layout.begin().add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
				.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
				.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true).end();
			const auto renderer = bgfx::getRendererType();
			state.program = bgfx::createProgram(
				bgfx::createEmbeddedShader(s_imguiShaders, renderer, "vs_ocornut_imgui"),
				bgfx::createEmbeddedShader(s_imguiShaders, renderer, "fs_imgui"), true);
			state.sampler = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler);
			FROST_ASSERT(bgfx::isValid(state.program) && bgfx::isValid(state.sampler),
				"Failed to create ImGui renderer.");
			bgfx::setViewName(state.view, "ImGui");
		}

		static void beginFrame(ResT<TimeResource> _time, ResT<DisplayResource> _display,
			ResT<InputResource> _input, ResMutT<ImGuiResource> _resource)
		{
			FROST_PROFILER_SCOPE("ImGuiSystem::beginFrame", 0xffaa88cc);
			ImGuiResource& state = *_resource;
			ImGui::SetCurrentContext(state.context);
			ImGuiIO& io = ImGui::GetIO();
			int width = 0, height = 0;
			SDL_GetWindowSize(state.window, &width, &height);
			if (0 == _display->width || 0 == _display->height ||
				0 != (SDL_GetWindowFlags(state.window) & SDL_WINDOW_MINIMIZED))
			{
				width = height = 0;
			}
			io.DisplaySize = ImVec2(float(width), float(height));
			io.DisplayFramebufferScale = ImVec2(width > 0 ? float(_display->width) / float(width) : 1.0f,
				height > 0 ? float(_display->height) / float(height) : 1.0f);
			io.DeltaTime = _time->delta > 0.0 ? float(_time->delta) : 1.0f / 60.0f;
			updateImGuiInput(state, *_input);
			ImGui::NewFrame();
			state.frame = true;
		}

		static void render(ResMutT<ImGuiResource> _resource)
		{
			FROST_PROFILER_SCOPE("ImGuiSystem::render", 0xffaa88cc);
			ImGuiResource& state = *_resource;
			if (!state.frame) { return; }
			ImGui::SetCurrentContext(state.context);
			ImGui::Render();
			state.frame = false;
			renderImGui(state, *ImGui::GetDrawData());
			if (0 == (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NoMouseCursorChange) &&
				SDL_GetMouseFocus() == state.window && !SDL_GetWindowRelativeMouseMode(state.window))
			{
				const ImGuiMouseCursor cursor = ImGui::GetMouseCursor();
				if (ImGui::GetIO().MouseDrawCursor || cursor == ImGuiMouseCursor_None) { SDL_HideCursor(); }
				else
				{
					SDL_Cursor* shape = state.cursors[cursor];
					if (NULL != shape && SDL_GetCursor() != shape) { SDL_SetCursor(shape); }
					SDL_ShowCursor();
				}
			}
		}

		static void shutdown(ResMutT<ImGuiResource> _resource)
		{
			FROST_PROFILER_SCOPE("ImGuiSystem::shutdown", 0xffaa88cc);
			ImGuiResource& state = *_resource;
			if (NULL == state.context) { return; }
			ImGui::SetCurrentContext(state.context);
			if (state.frame) { ImGui::EndFrame(); state.frame = false; }
			SDL_StopTextInput(state.window);
			for (ImTextureData* texture : ImGui::GetPlatformIO().Textures)
			{
				if (1 == texture->RefCount && texture->GetTexID() != ImTextureID_Invalid)
				{ texture->SetStatus(ImTextureStatus_WantDestroy); updateImGuiTexture(*texture); }
			}
			ImGuiIO& io = ImGui::GetIO();
			io.BackendPlatformUserData = io.BackendRendererUserData = NULL;
			io.BackendPlatformName = io.BackendRendererName = NULL;
			io.BackendFlags = ImGuiBackendFlags_None;
			ImGui::DestroyContext(state.context); state.context = NULL;
			for (SDL_Cursor*& cursor : state.cursors) { SDL_DestroyCursor(cursor); cursor = NULL; }
			SDL_ShowCursor();
			SDL_free(state.clipboard); state.clipboard = NULL;
			if (bgfx::isValid(state.sampler)) { bgfx::destroy(state.sampler); }
			if (bgfx::isValid(state.program)) { bgfx::destroy(state.program); }
			state.sampler = BGFX_INVALID_HANDLE; state.program = BGFX_INVALID_HANDLE;
		}
	};

} // namespace frost

#endif // FROST_PLUGIN_IMGUI_P_H_HEADER_GUARD
