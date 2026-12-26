/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_GRAPHICS_H_HEADER_GUARD
#define FROST_PLUGIN_GRAPHICS_H_HEADER_GUARD

#include <mesh/skin.h>
#include <frost/ecs.h>
#include <frost/reflection.h>
#include <frost/asset.h>
#include <frost/handle.h>
#include <frost/math.h>
#include <frost/string.h>

namespace frost
{
	FROST_HANDLE(MeshHandle);
	FROST_ERROR_RESULT(kErrorMeshCreate, FROST_MAKEFOURCC('m', 's', 'h', 'c') );
	FROST_ERROR_RESULT(kErrorMeshFormat, FROST_MAKEFOURCC('m', 's', 'h', 'f') );
	constexpr uint32_t kAssetTypeMesh = FROST_MAKEFOURCC('M', 'E', 'S', 'H');
	constexpr uint32_t kMeshVersion = 6;

	FROST_HANDLE(TextureHandle);
	FROST_ERROR_RESULT(kErrorTextureCreate, FROST_MAKEFOURCC('t', 'x', 'c', 'r') );
	FROST_ERROR_RESULT(kErrorTextureFormat, FROST_MAKEFOURCC('t', 'x', 'f', 'm') );
	constexpr uint32_t kAssetTypeTexture = FROST_MAKEFOURCC('T', 'E', 'X', 'R');
	constexpr uint32_t kTextureVersion = 2;

	FROST_HANDLE(MaterialHandle);
	FROST_ERROR_RESULT(kErrorMaterialCreate, FROST_MAKEFOURCC('m', 't', 'c', 'r') );
	FROST_ERROR_RESULT(kErrorMaterialFormat, FROST_MAKEFOURCC('m', 't', 'f', 'm') );
	constexpr uint32_t kAssetTypeMaterial = FROST_MAKEFOURCC('M', 'A', 'T', 'L');
	constexpr uint32_t kMaterialVersion = 1;

	constexpr uint32_t kMaterialPayloadSize = 96; // TODO: Should not be here

	///
	struct RendererType
	{
		enum Enum
		{
			Noop,       //!< No rendering.
			Agc,        //!< AGC
			Direct3D11, //!< Direct3D 11.0
			Direct3D12, //!< Direct3D 12.0
			Gnm,        //!< GNM
			Metal,      //!< Metal
			Nvn,        //!< NVN
			OpenGLES,   //!< OpenGL ES 3.0+
			OpenGL,     //!< OpenGL 4.3+
			Vulkan,     //!< Vulkan
			WebGPU,     //!< WebGPU

			Count		//!< Auto detection.
		};
	};

	///
	struct CameraProjection
	{
		enum Enum
		{
			Perspective,
			Orthographic,

			Count
		};
	};

	///
	struct TextureAssetFlags
	{
		enum : uint32_t
		{
			Srgb = 0x1
		};
	};

	///
	struct MaterialTexture
	{
		enum Enum
		{
			BaseColor,
			Normal,
			MetallicRoughness,
			Occlusion,
			Emissive,

			Count
		};
	};

	///
	struct MaterialFlags
	{
		enum : uint32_t
		{
			Masked = 0x1,
			DoubleSided = 0x2
		};
	};

	///
	struct TextureSampler
	{
		enum : uint32_t
		{
			ClampU = 0x1,
			ClampV = 0x2,
			MirrorU = 0x4,
			MirrorV = 0x8,
			Point = 0x10,
			Anisotropic = 0x20,
		};
	};

	///
	struct MeshFormat
	{
		enum : uint32_t
		{
			VertexCompressed = 0x1,
			IndexCompressed  = 0x2,
			Index32          = 0x4,
		};
	};

	template<> struct ReflectAsset<MeshHandle> : ReflectHandle<MeshHandle> { static constexpr uint32_t assetType = kAssetTypeMesh; };
	template<> struct ReflectAsset<TextureHandle> : ReflectHandle<TextureHandle> { static constexpr uint32_t assetType = kAssetTypeTexture; };
	template<> struct ReflectAsset<MaterialHandle> : ReflectHandle<MaterialHandle> { static constexpr uint32_t assetType = kAssetTypeMaterial; };

	FROST_REFLECT_ENUM(CameraProjection::Enum, "Perspective", "Orthographic");

	///
	struct MaterialCreate
	{
		float baseColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		Vec3 emissive = { 0.0f, 0.0f, 0.0f };
		float emissiveStrength = 1.0f;
		float metallic = 0.0f;
		float roughness = 1.0f;
		float normalScale = 1.0f;
		float occlusionStrength = 1.0f;
		uint32_t flags = 0;
		float alphaCutoff = 0.5f;
		TextureHandle textures[MaterialTexture::Count];
		uint32_t samplers[MaterialTexture::Count] = {};
	};

	///
	/// Generic scene visibility; ancestors can hide an entire subtree.
	struct VisibilityComponent { bool visible = true; };
	inline bool isVisible(const World& world, Entity entity)
	{
		for (Entity current = entity; world.contains(current); current = world.getParent(current))
			if (const auto* visibility = world.get<VisibilityComponent>(current); visibility && !visibility->visible)
				return false;
		return true;
	}
	struct MeshComponent
	{
		MeshHandle handle;
		bool castShadows = true;
		bool isStatic =
			true; //!< Fixed world transform at runtime. Prepare once; authored edits rebuild static data.

		FROST_REFLECT(MeshComponent, handle, castShadows, isStatic);
	};

	///
	struct TransformComponent
	{
		Vec3 position = { 0.0f, 0.0f, 0.0f };
		Quaternion rotation = { 0.0f, 0.0f, 0.0f, 1.0f };
		Vec3 scale = { 1.0f, 1.0f, 1.0f };

		FROST_REFLECT(TransformComponent, position, rotation, scale);
	};

	///
	struct DirectionalLightComponent
	{
		Vec3 color = { 1.0f, 1.0f, 1.0f };     //!< Linear RGB illumination, clamped nonnegative.
		float intensity = 1.0f; //!< Nonnegative multiplier; zero disables the light.
		bool isStatic = false; //!< Cache light parameters once; shading and camera-dependent shadows still run each frame.
		FROST_REFLECT(DirectionalLightComponent, color, intensity, isStatic);
	};

	/// All cameras and lights use TransformComponent. Local +Z is the viewing/emission direction.
	struct PointLightComponent
	{
		Vec3 color = { 1.0f, 1.0f, 1.0f };
		float intensity = 10.0f; //!< Candela, with inverse square attenuation.
		float range = 10.0f;
		float sourceRadius = 0.05f;
		bool castShadows = true;
		bool cacheShadows = true; //!< Cache static casters; movable casters still render every frame.

		FROST_REFLECT(PointLightComponent, color, intensity, range, sourceRadius, castShadows, cacheShadows);
	};

	struct SpotLightComponent
	{
		Vec3 color = { 1.0f, 1.0f, 1.0f };
		float intensity = 10.0f;
		float range = 10.0f;
		float sourceRadius = 0.05f;
		float innerAngle = 25.0f; //!< Cone half angles in degrees.
		float outerAngle = 40.0f;
		bool castShadows = true;
		bool cacheShadows = true; //!< Cache static casters; movable casters still render every frame.

		FROST_REFLECT(SpotLightComponent, color, intensity, range, sourceRadius, innerAngle, outerAngle, castShadows, cacheShadows);
	};

	struct RectLightComponent
	{
		Vec3 color = { 1.0f, 1.0f, 1.0f };
		float intensity = 10.0f; //!< Emitted radiance per unit area.
		float range = 10.0f;
		float sourceRadius = 0.05f;
		float width = 1.0f;
		float height = 1.0f;
		bool twoSided = false;
		bool castShadows = true; //!< Visibility is sampled from the rectangle center.
		bool cacheShadows = true; //!< Cache static casters; movable casters still render every frame.

		FROST_REFLECT(RectLightComponent, color, intensity, range, sourceRadius, width, height, twoSided, castShadows, cacheShadows);
	};

	/// Captures the sky in HDR. Color and intensity scale diffuse environment lighting.
	struct SkyLightComponent
	{
		Vec3 color = { 1.0f, 1.0f, 1.0f };
		float intensity = 1.0f;
		bool isStatic = false; //!< Capture once when true, every frame otherwise.
		uint16_t resolution = 256;
		FROST_REFLECT(SkyLightComponent, color, intensity, isStatic, resolution);
	};

	struct ProbeView
	{
		enum Enum
		{
			Irradiance,
			SkyDiffuse,
			IndirectDiffuse,
			Distance,
			Validity,

			Count
		};
	};
	FROST_REFLECT_ENUM(ProbeView::Enum, "Irradiance", "SkyDiffuse", "IndirectDiffuse", "Distance", "Validity");

	/// One fixed DDGI volume. TransformComponent positions, rotates and scales its local bounds.
	/// The first visible volume supplies diffuse GI; no volume means no diffuse GI.
	struct ProbeVolumeComponent
	{
		Vec3 size = { 10.0f, 10.0f, 10.0f }; //!< Full local dimensions, centered on the entity.
		float spacing = 1.0f; //!< Desired maximum world-space distance between probes.
		uint16_t rays = 128;
		float maxDistance = 500.0f;
		float hysteresis = 0.97f; //!< Every probe updates every frame.
		float normalBias = 0.05f;
		float viewBias = 0.0f;
		float intensity = 1.0f;
		bool showProbes = false;
		float probeRadius = 0.12f;
		ProbeView::Enum probeView = ProbeView::Irradiance;
		bool showInactive = true;
		FROST_REFLECT(ProbeVolumeComponent, size, spacing, rays, maxDistance, hysteresis,
			normalBias, viewBias, intensity, showProbes, probeRadius, probeView, showInactive);
	};

	struct LocalShadowResource
	{
		uint16_t resolution = 512; //!< Read at startup; clamped to the device's atlas size limit.
		uint16_t maxPointLights = 30; //!< Startup point/rect capacity; combined capacities must not exceed 30.
		uint16_t maxSpotLights = 0; //!< Startup spotlight capacity.
		float depthBias = 0.002f; //!< World units.
		float normalBias = 0.01f;
		float nearPlane = 0.01f; //!< Shadow clipping in world units, independent of emitter size.
		uint32_t revision =
			0; //!< Increment to force rebuilding static geometry and local-shadow caches.
	};

	/// Cascaded directional shadows.
	struct DirectionalShadowResource
	{
		Entity light;
		uint16_t resolution = 4096;//1024;
		float distance = 40.0f;//150.0f;
		float splitLambda = 0.7f;
		float casterDistance = 0.0f; //!< Zero includes the scene caster extent; positive values
									 //!< explicitly limit upstream reach.
		float depthBias = 0.05f; //!< World units, independent of the cascade depth range.
		float normalBias = 1.0f;
		float blend = 0.1f;
		float filterRadius = 1.0f;
	};

	/// Hillaire atmosphere. Distances are kilometres, coefficients are per kilometre.
	/// Transform position places the ground at world origin by default; world units are metres.
	/// A DirectionalLightComponent on this entity supplies sunlight through its world rotation.
	struct SkyAtmosphereComponent
	{
		float bottomRadius = 6360.0f;
		float atmosphereHeight = 100.0f;
		Vec3 rayleighScattering = { 0.005802f, 0.013558f, 0.0331f };
		float rayleighHeight = 8.0f;
		float mieScattering = 0.003996f;
		float mieAbsorption = 0.000444f;
		float mieHeight = 1.2f;
		float mieAnisotropy = 0.8f;
		Vec3 ozoneAbsorption = { 0.00065f, 0.001881f, 0.000085f };
		Vec3 groundAlbedo = { 0.3f, 0.3f, 0.3f };
		float multipleScattering = 1.0f;
		float sunAngularDiameter = 0.53f;

		FROST_REFLECT(SkyAtmosphereComponent, bottomRadius, atmosphereHeight, rayleighScattering, rayleighHeight,
			mieScattering, mieAbsorption, mieHeight, mieAnisotropy, ozoneAbsorption, groundAlbedo, multipleScattering, sunAngularDiameter);
	};

	///
	struct CameraComponent
	{
		CameraProjection::Enum projection = CameraProjection::Perspective;
		float fov = 90.0f;
		float orthographicHeight = 10.0f;
		float nearPlane = 0.1f;
		float farPlane = 1000.0f;
		float exposure = -3.0f;

		FROST_REFLECT(CameraComponent, projection, fov, orthographicHeight, nearPlane, farPlane, exposure);
	};

	/// Explicit camera entity; it must contain CameraComponent and TransformComponent.
	struct ActiveCameraResource
	{
		Entity entity;
	};

	/// Submitted work for the most recently prepared frame.
	struct MeshPassStats
	{
		uint32_t draws = 0;
		uint32_t instances = 0;
		uint32_t culled = 0;
		uint32_t masked = 0;
		uint64_t triangles = 0, vertices = 0;
		uint32_t nodesTested = 0, meshesTested = 0, candidates = 0;
		uint32_t views[6] = {};
	};

	struct GraphicsStatsResource
	{
		MeshPassStats geometry;
		MeshPassStats shadows;
		MeshPassStats localShadows;
		MeshPassStats cachedLocalShadows;
		uint32_t shadowCaptures = 0;
		uint32_t localLights = 0;
		uint32_t meshes = 0;
		uint32_t visibleMeshes = 0;
		uint32_t sharedGeometries = 0;
		uint32_t bvhNodes = 0, bvhBuilds = 0, bvhRefits = 0;
		uint64_t bvhBytes = 0;
		double spatialUpdateMs = 0, bvhBuildMs = 0, bvhRefitMs = 0;
		uint64_t meshBvhBytes = 0;
		uint64_t raySceneBytes = 0, rayUploadBytes = 0;
		uint32_t giProbes = 0, giRays = 0;
		uint64_t giBytes = 0;
		uint16_t giProbeCount[3] = {};
		uint32_t bvhDebugNodes = 0, bvhDebugEntity = UINT32_MAX;
	};

	/// A ray is origin + direction * distance. Direction need not be normalized.
	struct GraphicsRay
	{
		Vec3 origin = { 0, 0, 0 }, direction = { 0, 0, 1 };
		float tMin = 0.001f, tMax = kFloatLargest;
		uint32_t mask = 1; //!< Bit 0: geometry, bit 1: shadow casters.
		bool anyHit = false, cullBackFaces = true;
	};
	struct GraphicsHit
	{
		Entity entity;
		MaterialHandle material;
		uint32_t triangle = UINT32_MAX, section = 0;
		float distance = kFloatLargest, u = 0, v = 0;
		Vec3 normal = { 0, 0, 0 };
		float texcoord[2] = {};
	};

	/// Query the most recently prepared graphics scene, including off-camera instances.
	/// Masked materials use base-level alpha with their authored wrap/filter settings.
	bool raycast(const World& _world, const GraphicsRay& _ray, GraphicsHit& _hit);

	///
	MeshHandle createMesh(const Memory* _mem, const MaterialHandle* _materials, uint16_t _numMaterials, Error* _err = ErrorIgnore{});

	///
	MeshHandle createMesh(const Memory* _mem, Error* _err = ErrorIgnore{});

	/// Create owned material bindings sharing the source mesh geometry. Invalid overrides keep the source material.
	MeshHandle createMesh(MeshHandle _source, const MaterialHandle* _materials, uint16_t _numMaterials, Error* _err = ErrorIgnore{});

	///
	frost::MeshSkinView getMeshSkin(MeshHandle _handle);

	Guid getGuid(MeshHandle _handle);

	///
	void addRef(MeshHandle _handle);

	///
	void release(MeshHandle _handle);

	///
	uint16_t getMeshMaterialCount(MeshHandle _handle);

	///
	StringView getMeshMaterialName(MeshHandle _handle, uint16_t _slot);

	///
	TextureHandle createTexture(const Memory* _mem, Error* _err = ErrorIgnore{});

	///
	Guid getGuid(TextureHandle _handle);

	///
	void addRef(TextureHandle _handle);

	///
	void release(TextureHandle _handle);

	///
	MaterialHandle createMaterial(const MaterialCreate& _desc, Error* _err = ErrorIgnore{});

	///
	MaterialHandle createMaterial(const Memory* _mem, const TextureHandle* _textures, uint16_t _numTextures, Error* _err = ErrorIgnore{});

	///
	Guid getGuid(MaterialHandle _handle);

	///
	void addRef(MaterialHandle _handle);

	///
	void release(MaterialHandle _handle);

} // namespace frost

#endif // FROST_PLUGIN_GRAPHICS_H_HEADER_GUARD
