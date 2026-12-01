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
		float lodPixels = 128.0f;
		bool diffuseGi = true;
		bool preventBanding = true;
	};

	/// HDR lens scattering, evaluated every frame before tone mapping.
	struct BloomSettings
	{
		bool enabled = true;
		float intensity = 0.04f; //!< Fraction of scene radiance scattered by the lens, [0, 1].
		float scatter = 0.7f; //!< Weight of the broader pyramid levels, [0, 1].
	};

	/// Viewport diagnostics. Budgets are counts, not estimates of GPU milliseconds.
	struct GraphicsDebugView
	{
		enum Enum
		{
			Lit,
			BaseColor,
			Normals,
			Roughness,
			Metallic,
			AmbientVisibility,
			Emissive,
			LinearDepth,
			DirectDiffuse,
			DirectSpecular,
			SkyDiffuse,
			IndirectDiffuse,
			LightBudget,
			ShadowBudget,
			VertexBudget,
			DirectionalShadow,
			PointShadow,
			SpotShadow,
			DiffuseLighting,
			RayNormals,

			Count
		};
	};
	FROST_REFLECT_ENUM(GraphicsDebugView::Enum, "Lit", "BaseColor", "Normals", "Roughness", "Metallic",
		"AmbientVisibility", "Emissive", "LinearDepth", "DirectDiffuse", "DirectSpecular", "SkyDiffuse",
		"IndirectDiffuse", "LightBudget", "ShadowBudget", "VertexBudget", "DirectionalShadow", "PointShadow",
		"SpotShadow", "DiffuseLighting", "RayNormals");

	struct GraphicsDebugSettings
	{
		GraphicsDebugView::Enum view = GraphicsDebugView::Lit;
		uint32_t lightBudget = 4;
		uint32_t shadowBudget = 64; //!< Shadow texel comparisons per pixel, upper bound.
		uint32_t vertexBudget = 512; //!< Projected mesh vertices per 32-pixel tile.
		float depthRange = 50.0f;
		uint16_t shadowLayer = 0;
		uint8_t shadowFace = 0;
		bool staticShadows = false;
		bool bvhDebug = false;
		bool bvhDebugXray = false;
		bool bvhDebugLeaves = false;
		bool bvhDebugMesh = false;
		bool bvhDebugInstances = false; //!< Display individual world-space mesh bounds in the scene view.
		uint8_t bvhDebugDepth = 4;
		int32_t bvhDebugEntity = -1; //!< -1 selects the mesh under the camera.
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
