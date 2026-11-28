/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PROFILER_H_HEADER_GUARD
#define FROST_PROFILER_H_HEADER_GUARD

#include "frost.h"

namespace frost
{
	/// CPU instrumentation sink. Events are nested and balanced on the calling thread.
	/// Names must be string literals. The default sink uses Superluminal when installed.
	struct FROST_NO_VTABLE ProfilerI
	{
		virtual ~ProfilerI() = default;
		virtual void begin(const char* _name, uint32_t _abgr, const char* _file, uint16_t _line) = 0;
		virtual void end() = 0;
	};

	ProfilerI* getProfiler();

	/// Set at application startup, before worker threads or scopes begin.
	/// The caller owns the sink and must keep it alive until all scopes have ended.
	/// NULL restores the default sink.
	void setProfiler(ProfilerI* _profiler);

	class ProfilerScope
	{
		FROST_CLASS(ProfilerScope, NO_COPY);
	public:
		ProfilerScope(const char* _name, uint32_t _abgr, const char* _file, uint16_t _line)
			: m_profiler(getProfiler())
		{
			m_profiler->begin(_name, _abgr, _file, _line);
		}
		~ProfilerScope() { m_profiler->end(); }
	private:
		ProfilerI* m_profiler;
	};
} // namespace frost

#if FROST_CONFIG_PROFILER
#	define FROST_PROFILER_SCOPE(_name, _abgr) frost::ProfilerScope FROST_CONCATENATE(profilerScope, __LINE__)(_name, _abgr, __FILE__, uint16_t(__LINE__))
#	define FROST_PROFILER_BEGIN(_name, _abgr) frost::getProfiler()->begin(_name, _abgr, __FILE__, uint16_t(__LINE__))
#	define FROST_PROFILER_END() frost::getProfiler()->end()
#else
#	define FROST_PROFILER_SCOPE(_name, _abgr) FROST_NOOP()
#	define FROST_PROFILER_BEGIN(_name, _abgr) FROST_NOOP()
#	define FROST_PROFILER_END() FROST_NOOP()
#endif

#endif // FROST_PROFILER_H_HEADER_GUARD
