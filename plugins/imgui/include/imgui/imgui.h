/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_IMGUI_H_HEADER_GUARD
#define FROST_PLUGIN_IMGUI_H_HEADER_GUARD

#include <imgui.h>
#include <bgfx/bgfx.h>

namespace frost
{
	/// Texture identifier for ImGui::Image and other Dear ImGui image widgets.
	/// The caller retains ownership of the bgfx texture.
	inline ImTextureID imguiTexture(bgfx::TextureHandle _texture)
	{
		return bgfx::isValid(_texture) ? ImTextureID(_texture.idx) + 1 : ImTextureID_Invalid;
	}

} // namespace frost

#endif // FROST_PLUGIN_IMGUI_H_HEADER_GUARD
