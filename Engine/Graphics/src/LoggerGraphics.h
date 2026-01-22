#pragma once

#include "Logging/Logger.h"


namespace lumine
{

class LoggerGraphics
{
public:

	static void create() { Logger::create("Graphics"); }

	static inline const LoggerFunction<LogLevel::Trace> trace{ "Graphics" };
	static inline const LoggerFunction<LogLevel::Debug> debug{ "Graphics" };
	static inline const LoggerFunction<LogLevel::Info> info{ "Graphics" };
	static inline const LoggerFunction<LogLevel::Warning> warning{ "Graphics" };
	static inline const LoggerFunction<LogLevel::Error> error{ "Graphics" };
	static inline const LoggerFunction<LogLevel::Critical> critical{ "Graphics" };

};

}
