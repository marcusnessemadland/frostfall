/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include "device/plugin.h"

#include "sdl.h"

#include <frost/timer.h> // frost::Ticks

namespace frost
{
	void DevicePlugin::build(App& _app)
	{
		FROST_PROFILER_SCOPE("device::build", 0xffaaaaaa);

		// Resources
		_app.insertResource<SdlControlResource>(SdlControlResource{ &_app }); // For exiting application
		_app.insertResource<DisplayResource>();
		_app.insertResource<InputResource>();

		// Systems
		_app.addSystems(EcsStage::Startup, SdlSystem::startup);
		_app.addSystems(EcsStage::PreUpdate, SdlSystem::update);
		_app.addSystems(EcsStage::PostShutdown, SdlSystem::shutdown);

		// Runner
		_app.setRunner([](App& _app, void*)
		{
			// Run startup with zero delta before starting the frame clock.
			if (!_app.update())
			{
				return;
			}

			// Game loop..
			Ticks previous = getNow();
			while (!_app.shouldExit())
			{
				FROST_PROFILER_SCOPE("Frame", 0xffeeeeee);

				const Ticks now = getNow();
				const double delta = toSeconds<double>(now - previous);
				previous = now;

				if (!_app.update(delta))
				{
					break;
				}
			}
		});
	}

} // namespace frost
