/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_GRAPHICS_PASS_GEOMETRY_H
#define FROST_GRAPHICS_PASS_GEOMETRY_H

#include "graphics_p.h"

#include <frost/profiler.h>

namespace frost
{

	struct GBufferResource
	{
		bgfx::ProgramHandle program = BGFX_INVALID_HANDLE, instancedProgram = BGFX_INVALID_HANDLE;
	};
	struct GBufferSystem
	{
		static void startup(ResMutT<GBufferResource> _gbuffer)
		{
			FROST_PROFILER_SCOPE("GBufferSystem::startup", 0xff66aadd);
			bgfx::setViewName(kRenderPassGeometry, "Geometry");
			bgfx::setViewMode(kRenderPassGeometry, bgfx::ViewMode::Default);

			const bgfx::RendererType::Enum type = bgfx::getRendererType();

			_gbuffer->program = bgfx::createProgram(
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "vs_deferred_geom"),
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "fs_deferred_geom"), true);

			_gbuffer->instancedProgram = bgfx::createProgram(
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "vs_deferred_geom_instanced"),
				bgfx::createEmbeddedShader(s_embeddedShaders, type, "fs_deferred_geom"), true);

		}

		static void update(ResT<RenderFrame> _frame, ResT<MeshRenderResource> _render,
			ResT<GraphicsSettings> _settings, ResMutT<MeshDrawResource> _draws,
			ResMutT<GraphicsStatsResource> _stats, ResT<GBufferResource> _gbuffer, ResT<SceneTargets> _targets)
		{
			FROST_PROFILER_SCOPE("GBufferSystem::update", 0xff66aadd);
			if (0 == _frame->width || 0 == _frame->height) { return; }
			bgfx::setViewRect(kRenderPassGeometry, 0, 0, _frame->width, _frame->height);
			bgfx::setViewFrameBuffer(kRenderPassGeometry, _targets->geometry);
			bgfx::setViewClear(kRenderPassGeometry, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 1.0f, 0, 0, 0, 0, 0);
			bgfx::setViewTransform(kRenderPassGeometry, _frame->view, _frame->projection);
			bgfx::touch(kRenderPassGeometry);
			MeshPass pass;
			pass.view = kRenderPassGeometry;
			pass.programs[0] = _gbuffer->program;
			pass.instancedPrograms[0] = _gbuffer->instancedProgram;
			pass.state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS;
			MeshView view;
			view.frustum = _frame->frustum;
			gatherMeshes(*_render, *_draws, pass, &view, 1, *_settings, _stats->geometry);
			submitMeshes(*_draws, s_materialContext->uniforms, pass, *_settings, _stats->geometry);
		}
		static void shutdown(ResMutT<GBufferResource> _gbuffer)
		{
			FROST_PROFILER_SCOPE("GBufferSystem::shutdown", 0xff66aadd);
			bgfx::destroy(_gbuffer->program);
			bgfx::destroy(_gbuffer->instancedProgram);
		}
	};

} // namespace frost

#endif // FROST_GRAPHICS_PASS_GEOMETRY_H
