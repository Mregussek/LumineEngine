#pragma once

#include "Logging/Logger.h"


namespace lumine
{

class LoggerVk
{
public:

	static void create() { Logger::create("Vulkan"); }

	static inline const LoggerFunction<LogLevel::Trace> trace{ "Vulkan" };
	static inline const LoggerFunction<LogLevel::Debug> debug{ "Vulkan" };
	static inline const LoggerFunction<LogLevel::Info> info{ "Vulkan" };
	static inline const LoggerFunction<LogLevel::Warning> warning{ "Vulkan" };
	static inline const LoggerFunction<LogLevel::Error> error{ "Vulkan" };
	static inline const LoggerFunction<LogLevel::Critical> critical{ "Vulkan" };

};


#define VKTRACE(...) LoggerVk::trace(__VA_ARGS__)
#define VKDEBUG(...) LoggerVk::debug(__VA_ARGS__)
#define VKINFO(...) LoggerVk::info(__VA_ARGS__)
#define VKWARNING(...) LoggerVk::warning(__VA_ARGS__)
#define VKERROR(...) LoggerVk::error(__VA_ARGS__)
#define VKCRITICAL(...) LoggerVk::critical(__VA_ARGS__)

}
