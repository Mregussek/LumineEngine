#pragma once

#include "Logging/Logger.h"


namespace lumine
{

class LoggerTools
{
public:

	static void create() { Logger::create("Tools"); }

	static constexpr LoggerFunction<LogLevel::Trace> trace{ "Tools" };
	static constexpr LoggerFunction<LogLevel::Debug> debug{ "Tools" };
	static constexpr LoggerFunction<LogLevel::Info> info{ "Tools" };
	static constexpr LoggerFunction<LogLevel::Warning> warning{ "Tools" };
	static constexpr LoggerFunction<LogLevel::Error> error{ "Tools" };
	static constexpr LoggerFunction<LogLevel::Critical> critical{ "Tools" };

};

}
