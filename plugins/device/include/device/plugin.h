/*
* Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_DEVICE_PLUGIN_H_HEADER_GUARD
#define FROST_PLUGIN_DEVICE_PLUGIN_H_HEADER_GUARD

#include "device/device.h"

#include <frost/ecs.h>

namespace frost
{
	/// Const device configuration read on startup.
	///
	struct DeviceDesc
	{
		const char* title = "frost"; //!< Window title, read during Startup.
		uint32_t width = 1280; 		 //!< Initial window width in screen coordinates.
		uint32_t height = 720; 		 //!< Initial window height in screen coordinates.
	};

	/// Runtime device configuration read every frame.
	///
	/// @remark Available after plugin is built.
	///
	struct DeviceSettings
	{
		// TODO: Fullscreen bool? Anything else that should be runtime?
	};

	/// Creates the window and registers device/input resources and systems.
	///
	/// @remark Insert `DeviceDesc` before plugin is added to application.
	///
	struct DevicePlugin : PluginI
	{
		virtual void build(App& _app) override;
	};

} // namespace frost

#endif // FROST_PLUGIN_DEVICE_PLUGIN_H_HEADER_GUARD
