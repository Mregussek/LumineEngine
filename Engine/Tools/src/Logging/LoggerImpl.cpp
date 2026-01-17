
module;

#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>

#include <source_location>

#include "Types.h"
#undef ERROR

module LoggerImpl;


namespace lumine
{

void LoggerImpl::create(const char* loggerName)
{
	std::shared_ptr<spdlog::logger> pLogger = spdlog::stdout_color_mt(loggerName);
	pLogger->set_pattern("%^%T:[%!]:[%s:%#]>> %v%$");
	pLogger->set_level(spdlog::level::trace);
	spdlog::set_default_logger(pLogger);
}


void LoggerImpl::log2(u8 logLevel, const char* loggerName, std::source_location loc, const std::string& msg)
{
	spdlog::get(loggerName)->log(spdlog::source_loc{ loc.file_name(), static_cast<int>(loc.line()), loc.function_name() },
								 (spdlog::level::level_enum)logLevel,
								 msg);
}

}
