/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_IMGUI_CONFIG_H_HEADER_GUARD
#define FROST_PLUGIN_IMGUI_CONFIG_H_HEADER_GUARD

#include <imconfig.h>
#include <frost/frost.h>

// Use the bundled core without the bgfx example widgets or its separate STB implementation.
#undef IMGUI_INCLUDE_IMGUI_USER_H
#undef IMGUI_INCLUDE_IMGUI_USER_INL
#undef IMGUI_DISABLE_DEFAULT_ALLOCATORS
#undef IMGUI_DISABLE_STB_RECT_PACK_IMPLEMENTATION
#undef IMGUI_DISABLE_STB_TRUETYPE_IMPLEMENTATION
#undef IM_ASSERT
#define IM_ASSERT(_expr) FROST_ASSERT(_expr, "Dear ImGui assertion failed: %s", #_expr)

#endif // FROST_PLUGIN_IMGUI_CONFIG_H_HEADER_GUARD
