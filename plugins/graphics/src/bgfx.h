/*
* Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_GRAPHICS_BGFX_H_HEADER_GUARD
#define FROST_PLUGIN_GRAPHICS_BGFX_H_HEADER_GUARD

#include <frost/os.h>
#include <frost/profiler.h>

#include <bgfx/bgfx.h>

// Backend
namespace frost
{
	static bgfx::NativeWindowHandleType::Enum getBgfxWindowHandleType(NativeWindowHandleType::Enum _type)
	{
		// frost::NativeWindowHandleType is a maintained valid copy of bgfx::NativeWindowHandleType
		return static_cast<bgfx::NativeWindowHandleType::Enum>(_type);
	}

	static bgfx::RendererType::Enum getBgfxRendererType(RendererType::Enum _type)
	{
		// frost::RendererType is a maintained valid copy of bgfx::RendererType
		return static_cast<bgfx::RendererType::Enum>(_type);
	}

	// TODO:
	static void drawDebugStats()
	{
		// Perfomance stats TODO:
			{
				const bgfx::Stats* stats = bgfx::getStats();

				bgfx::dbgTextClear(0x00, false);

				const double cpuMs = stats->cpuTimerFreq > 0
					? double(stats->cpuTimeEnd - stats->cpuTimeBegin)
						* 1000.0 / double(stats->cpuTimerFreq)
					: 0.0;

				const double cpuToMs = stats->cpuTimerFreq > 0
					? 1000.0 / double(stats->cpuTimerFreq)
					: 0.0;

				const double frameMs = double(stats->cpuTimeFrame) * cpuToMs;
				const double fps = frameMs > 0.0 ? 1000.0 / frameMs : 0.0;

				const double gameMs = stats->numEncoders > 0
					? double(stats->encoderStats[0].cpuTimeEnd
						   - stats->encoderStats[0].cpuTimeBegin) * cpuToMs
					: 0.0;

				const double gpuMs = stats->gpuTimerFreq > 0
					? double(stats->gpuTimeEnd - stats->gpuTimeBegin)
						* 1000.0 / double(stats->gpuTimerFreq)
					: 0.0;

				constexpr uint8_t green = 0x0A;
				constexpr uint16_t padding = 1;
				constexpr uint16_t textWidth = 39; // Width of longest stats line
				const uint16_t x = stats->textWidth > textWidth + padding
					? stats->textWidth - textWidth - padding
					: 0;
				const uint16_t y = 2;

				bgfx::dbgTextPrintf(x, y + 0, 0x0A,
					"cpu(game):   %5.2f ms [ %5.2f ms ]",
					gameMs, 0.0f);

				bgfx::dbgTextPrintf(x, y + 1, 0x0A,
					"cpu(render): %5.2f ms [ %5.2f ms ]",
					cpuMs, 0.0f);

				bgfx::dbgTextPrintf(x, y + 2, 0x0A,
					"gpu:         %5.2f ms [ %5.2f ms ]",
					gpuMs, 0.0f);

				bgfx::dbgTextPrintf(x, y + 3, 0x0A,
					"framerate:   %5.2f fps",
					fps);

				constexpr double toMiB = 1.0 / (1024.0 * 1024.0);
				char vramUsed[24] = "N/A", memoryMax[24] = "N/A";
				if (stats->gpuMemoryUsed >= 0) { snprintf(vramUsed, sizeof(vramUsed), "%.1f", double(stats->gpuMemoryUsed) * toMiB); }
				if (stats->gpuMemoryMax > 0) { snprintf(memoryMax, sizeof(memoryMax), "%.1f", double(stats->gpuMemoryMax) * toMiB); }

				// bgfx has a shared GPU memory maximum, with no separate texture budget.
				bgfx::dbgTextPrintf(x, y + 4, green,
					"texture:     %7.1f / %7s MiB",
					double(stats->textureMemoryUsed) * toMiB, memoryMax);

				bgfx::dbgTextPrintf(x, y + 5, green,
					"vram:        %7s / %7s MiB",
					vramUsed, memoryMax);
			}

			// Build stats TODO:
			{
				const bgfx::Caps* caps = bgfx::getCaps();
				const bgfx::Stats* stats = bgfx::getStats();

				const char* renderer = bgfx::getRendererName(
					bgfx::getRendererType());

				const char* vendor = "Unknown";

				switch (caps->vendorId)
				{
				case 0x10DE: vendor = "NVIDIA"; break;
				case 0x1002: vendor = "AMD";    break;
				case 0x8086: vendor = "Intel";  break;
				case 0x106B: vendor = "Apple";  break;
				case 0x13B5: vendor = "ARM";    break;
				case 0x5143: vendor = "Qualcomm"; break;
				}

				constexpr uint8_t white = 0x0F;
				constexpr uint16_t x = 1;

				const uint16_t y = stats->textHeight > 3
					? stats->textHeight - 3
					: 0;

				bgfx::dbgTextPrintf(x, y, white,
					"%s %s @%s %s",
					renderer,
			#ifdef NDEBUG
					"release",
			#else
					"debug",
			#endif
					__DATE__,
					__TIME__);

				bgfx::dbgTextPrintf(x + 4, y + 1, white,
					"%s GPU [%04X:%04X]",
					vendor,
					caps->vendorId,
					caps->deviceId);
			}
	}

	struct BgfxSystem
	{
		static void startup(ResT<GraphicsDesc> _graphics, ResT<DisplayResource> _display)
		{
			bgfx::Init init;
			init.type = getBgfxRendererType(_graphics->type);
			init.vendorId = BGFX_PCI_ID_NONE; // Autoselect adapter.
			init.swapChain.nwh = _display->nativeWindow;
			init.swapChain.ndt = _display->nativeDisplay;
			init.platformData.type = getBgfxWindowHandleType(_display->nativeWindowHandleType);
			init.swapChain.width = _display->width;
			init.swapChain.height = _display->height;
			init.swapChain.flags = BGFX_SWAP_CHAIN_SRGB_BACKBUFFER;
			init.swapChain.formatDepthStencil = bgfx::TextureFormat::Count;
			init.reset = BGFX_RESET_NONE; // TODO: Expose vsync in GraphicsResource.

			// Initialize bgfx
			if (!bgfx::init(init))
			{
				debugPrintf("Failed to initialize bgfx.\n");
				frost::exit(kExitFailure, false);
			}

			// Set debug TODO: Make it within FROST_DEBUG macros?
			bgfx::setDebug(BGFX_DEBUG_TEXT);
		}

		static void update(ResT<DisplayResource> _display)
		{
			FROST_PROFILER_SCOPE("BgfxSystem::update", 0xff66aadd);
			if (0 == _display->width || 0 == _display->height)
			{
				// Minimized or disconnected monitor
				return;
			}

			// Reset on resize
			const bgfx::Stats* stats = bgfx::getStats();
			if (stats->width != _display->width || stats->height != _display->height)
			{
				bgfx::SwapChain swapChain;
				swapChain.width = _display->width;
				swapChain.height = _display->height;
				swapChain.flags = BGFX_SWAP_CHAIN_SRGB_BACKBUFFER;
				swapChain.formatDepthStencil = bgfx::TextureFormat::Count;
				bgfx::reset(BGFX_RESET_NONE, &swapChain);
			}
		}

		static void endFrame()
		{
			FROST_PROFILER_SCOPE("BgfxSystem::endFrame", 0xff66aadd);
			//drawDebugStats();

			// Includes synchronization with the rendering thread.
			FROST_PROFILER_SCOPE("bgfx::frame", 0xff999999);
			bgfx::frame();
		}

		static void shutdown()
		{
			bgfx::shutdown();
		}
	};

} // namespace frost

#endif // FROST_PLUGIN_GRAPHICS_BGFX_H_HEADER_GUARD
