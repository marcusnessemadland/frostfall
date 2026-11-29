/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_GRAPHICS_PLUGIN_H_HEADER_GUARD
#define FROST_PLUGIN_GRAPHICS_PLUGIN_H_HEADER_GUARD

#include "graphics.h"

namespace frost
{
	/// Const graphics configuration read on startup.
	///
	struct GraphicsDesc
	{
		RendererType::Enum type = RendererType::Count; //!< Renderer backend graphics API .

		/// TODO: Define macros for static arrays and make them synced with BGFX_CONFIG_ macros
		uint16_t maxMeshes = 4096;
		uint16_t maxTextures = 4096;
		uint16_t maxMaterials = 4096;

		uint8_t workerThreads = 3; //!< Up to three preparation workers; zero uses the main thread.
		bool preventBanding = true;
	};

	/// Runtime graphics configuration read every frame.
	///
	/// @remark Available after plugin is built.
	///
	struct GraphicsSettings
	{
		bool instancing = true;
		bool frustumCulling = true;
		bool bvhCulling = true; //!< Disable to compare against exhaustive pass gathering.
		bool lods = true;
		bool rayQueries = false; //!< Upload the spatial scene for compute consumers.
		bool rayDebug = false;	 //!< Display compute ray-hit normals. Also enables uploads.
		float lodPixels = 128.0f;
	};

	/// Creates the graphics api backend and handles rendering.
	///
	/// @remark Requires `DevicePlugin`.
	/// @remark Insert `GraphicsDesc` before plugin is added to application.
	///
	struct GraphicsPlugin : PluginI
	{
		virtual void build(App& _app) override;
	};

} // namespace frost

#endif // FROST_PLUGIN_GRAPHICS_PLUGIN_H_HEADER_GUARD
