#pragma once

#include "Logging/Logger.h"


namespace lumine
{

class LoggerTools
{
public:

	static void create() { Logger::create("Tools"); }

	static inline const LoggerFunction<LogLevel::Trace> trace{ "Tools" };
	static inline const LoggerFunction<LogLevel::Debug> debug{ "Tools" };
	static inline const LoggerFunction<LogLevel::Info> info{ "Tools" };
	static inline const LoggerFunction<LogLevel::Warning> warning{ "Tools" };
	static inline const LoggerFunction<LogLevel::Error> error{ "Tools" };
	static inline const LoggerFunction<LogLevel::Critical> critical{ "Tools" };

};

}
