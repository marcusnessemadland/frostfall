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
		bool bvhDebug = false;
		bool bvhDebugXray = false;
		bool bvhDebugLeaves = false;
		bool bvhDebugMesh = false;
		uint8_t bvhDebugDepth = 4;
		int32_t bvhDebugEntity = -1; //!< -1 selects the mesh under the camera.
		float lodPixels = 128.0f;
		bool diffuseGi = true;
		bool giProbes = false;
		bool giIndirectOnly = false;
		uint8_t giCascades = 4;
		uint16_t giProbeCount[3] = { 20, 10, 20 };
		uint16_t giRays = 128;
		float giSpacing = 1.5f;
		float giCascadeScale = 4.0f;
		float giCascadeBlend = 2.0f; //!< Continuous transition width in probe cells.
		float giMaxDistance = 500.0f;
		float giHysteresis = 0.97f; //!< Probe-space blending; every probe updates every frame.
		float giNormalBias = 0.05f; //!< World-space surface bias in meters.
		float giViewBias = 0.0f;
		float giIntensity = 1.0f;
		float giProbeRadius = 0.12f;
		int32_t giDebugCascade = -1; //!< -1 displays all cascades.
		uint8_t giDebugMode = 0; //!< Irradiance, cascade, distance, or probe validity.
		bool giShowInactive = true;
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
