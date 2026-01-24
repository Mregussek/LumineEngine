#pragma once

#include "Types.h"


namespace lumine
{

enum class LogLevel : u8 {
	Trace = 0,
	Debug = 1,
	Info = 2,
	Warning = 3,
	Error = 4,
	Critical = 5,
	Off = 6
};


#if defined(LUMINE_DEBUG) && LUMINE_DEBUG
	// Debug builds: Allow all logs including trace
	constexpr LogLevel MIN_LOG_LEVEL = LogLevel::Trace;
	#define LUMINE_LOGGING_ENABLED 1
#elif defined(LUMINE_RELEASE) && LUMINE_RELEASE
	// Release builds: Only warnings and above
	// Trace and Debug logs are completely removed from binary
	constexpr LogLevel MIN_LOG_LEVEL = LogLevel::Warning;
	#define LUMINE_LOGGING_ENABLED 1
#else
	// Fallback: Enable info and above
	constexpr LogLevel MIN_LOG_LEVEL = LogLevel::Info;
	#define LUMINE_LOGGING_ENABLED 1
#endif


template<LogLevel Level>
constexpr bool IsLogLevelEnabled()
{
	return Level >= MIN_LOG_LEVEL;
}

} // namespace lumine
