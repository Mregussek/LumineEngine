#pragma once

#include "Logging/Logger.h"


namespace lumine
{

class LoggerDX12
{
public:

	static void create() { Logger::create("DX12"); }

	static inline const LoggerFunction<LogLevel::Trace> trace{ "DX12" };
	static inline const LoggerFunction<LogLevel::Debug> debug{ "DX12" };
	static inline const LoggerFunction<LogLevel::Info> info{ "DX12" };
	static inline const LoggerFunction<LogLevel::Warning> warning{ "DX12" };
	static inline const LoggerFunction<LogLevel::Error> error{ "DX12" };
	static inline const LoggerFunction<LogLevel::Critical> critical{ "DX12" };

};

}
