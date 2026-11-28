/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include <frost/profiler.h>
#include <frost/superluminal.h>

namespace frost
{
	namespace
	{
		struct DefaultProfiler final : ProfilerI
		{
			DefaultProfiler() { api.load(); }
			void begin(const char* _name, uint32_t _abgr, const char* _file, uint16_t _line) override
			{
				FROST_UNUSED(_file, _line);
				api.beginEvent(_name, NULL, _abgr);
			}
			void end() override { api.endEvent(); }
			Superluminal api;
		};
		ProfilerI* s_profiler = NULL;
	}

	ProfilerI* getProfiler()
	{
		if (NULL != s_profiler) { return s_profiler; }
		static DefaultProfiler profiler;
		return &profiler;
	}

	void setProfiler(ProfilerI* _profiler) { s_profiler = _profiler; }
} // namespace frost
