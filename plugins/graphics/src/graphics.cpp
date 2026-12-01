/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include "graphics/plugin.h"

#include "graphics_p.h"
#include "loader.h"

#include "bgfx.h"

#include "targets.h"
#include "ray_scene.h"
#include "pass_geometry.h"
#include "pass_shadows.h"
#include "pass_light.h"
#include "pass_atmosphere.h"
#include "pass_skylight.h"
#include "pass_ddgi.h"
#include "pass_bloom.h"
#include "pass_debug.h"
#include "pass_tonemapping.h"

namespace frost
{

	void GraphicsPlugin::build(App& _app)
	{
		FROST_PROFILER_SCOPE("graphics::build", 0xffaaaaaa);

		// Resources
		_app.insertResource<ActiveCameraResource>();
		_app.insertResource<RenderFrame>();
		_app.insertResource<TransformResource>();
		_app.insertResource<MeshRenderResource>();
		_app.insertResource<MeshDrawResource>();
		_app.insertResource<RaySceneResource>();
		_app.insertResource<SceneTargets>();
		_app.insertResource<GBufferResource>();
		_app.insertResource<LightResource>();
		_app.insertResource<DirectionalShadowResource>();
		_app.insertResource<DirectionalShadowTargets>();
		_app.insertResource<LocalShadowResource>();
		_app.insertResource<LocalShadowTargets>();
		_app.insertResource<LocalLightResource>();
		_app.insertResource<LocalLightTargets>();
		_app.insertResource<DirectionalLightResource>();
		_app.insertResource<SkyAtmosphereResource>();
		_app.insertResource<SkyLightResource>();
		_app.insertResource<DiffuseGiResource>();
		_app.insertResource<BloomSettings>();
		_app.insertResource<BloomResource>();
		_app.insertResource<ToneMapResource>();
		_app.insertResource<GraphicsSettings>();
		_app.insertResource<GraphicsDebugSettings>();
		_app.insertResource<GraphicsDebugResource>();
		_app.insertResource<GraphicsStatsResource>();

		// Systems
		_app.addSystems(EcsStage::Startup, BgfxSystem::startup);
		_app.addSystems(EcsStage::Startup, TextureSystem::startup);
		_app.addSystems(EcsStage::Startup, MaterialSystem::startup);
		_app.addSystems(EcsStage::Startup, MeshSystem::startup);
		_app.addSystems(EcsStage::Startup, TransformSystem::startup);
		_app.addSystems(EcsStage::Startup, MeshRenderSystem::startup);
		_app.addSystems(EcsStage::Startup, MeshDrawSystem::startup);
		_app.addSystems(EcsStage::Startup, RaySceneSystem::startup);
		_app.addSystems(EcsStage::Startup, GBufferSystem::startup);
		_app.addSystems(EcsStage::Startup, DirectionalShadowSystem::startup);
		_app.addSystems(EcsStage::Startup, LocalLightSystem::startup);
		_app.addSystems(EcsStage::Startup, LocalShadowSystem::startup);
		_app.addSystems(EcsStage::Startup, SkyAtmosphereSystem::startup);
		_app.addSystems(EcsStage::Startup, SkyLightSystem::startup);
		_app.addSystems(EcsStage::Startup, DiffuseGiSystem::startup);
		_app.addSystems(EcsStage::Startup, LightSystem::startup);
		_app.addSystems(EcsStage::Startup, BloomSystem::startup);
		_app.addSystems(EcsStage::Startup, ToneMapSystem::startup);
		_app.addSystems(EcsStage::Startup, GraphicsDebugSystem::startup);

		_app.addSystems(EcsStage::PostUpdate, BgfxSystem::update);
		_app.addSystems(EcsStage::PostUpdate, TransformSystem::update);
		_app.addSystems(EcsStage::PostUpdate, RenderFrameSystem::update);
		_app.addSystems(EcsStage::PostUpdate, MeshRenderSystem::update);
		_app.addSystems(EcsStage::PostUpdate, RaySceneSystem::update);
		_app.addSystems(EcsStage::PostUpdate, TargetSystem::update);
		_app.addSystems(EcsStage::PostUpdate, LightSystem::collect);
		_app.addSystems(EcsStage::PostUpdate, LocalLightSystem::collect);
		_app.addSystems(EcsStage::PostUpdate, GBufferSystem::update);
		_app.addSystems(EcsStage::PostUpdate, DirectionalShadowSystem::update);
		_app.addSystems(EcsStage::PostUpdate, LocalShadowSystem::update);
		_app.addSystems(EcsStage::PostUpdate, LightSystem::update);
		_app.addSystems(EcsStage::PostUpdate, LocalLightSystem::update);
		_app.addSystems(EcsStage::PostUpdate, SkyAtmosphereSystem::update);
		_app.addSystems(EcsStage::PostUpdate, SkyLightSystem::update);
		_app.addSystems(EcsStage::PostUpdate, DiffuseGiSystem::update);
		_app.addSystems(EcsStage::PostUpdate, LightSystem::compose);
		_app.addSystems(EcsStage::PostUpdate, BloomSystem::update);
		_app.addSystems(EcsStage::PostUpdate, GraphicsDebugSystem::update);
		_app.addSystems(EcsStage::PostUpdate, ToneMapSystem::update);
		_app.addSystems(EcsStage::Last, BgfxSystem::endFrame);

		_app.addSystems(EcsStage::Shutdown, GraphicsDebugSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, ToneMapSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, BloomSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, DiffuseGiSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, LightSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, SkyLightSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, SkyAtmosphereSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, LocalShadowSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, LocalLightSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, DirectionalShadowSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, GBufferSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, TargetSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, MeshDrawSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, RaySceneSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, MeshRenderSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, MeshSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, MaterialSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, TextureSystem::shutdown);
		_app.addSystems(EcsStage::Shutdown, BgfxSystem::shutdown);
	}

} // namespace frost
