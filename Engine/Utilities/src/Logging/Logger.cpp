#include "Logging/Logger.h"

#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#undef ERROR

#include <memory>
#include <string>


namespace lumine
{

void Logger::create(const char* loggerName)
{
	std::shared_ptr<spdlog::logger> pLogger = spdlog::stdout_color_mt(loggerName);
	pLogger->set_pattern("%^%T:[%!]:[%s:%#]>> %v%$");
	pLogger->set_level(spdlog::level::trace);
	spdlog::set_default_logger(pLogger);
}


void Logger::log2(u8 logLevel, std::string_view loggerName, std::source_location loc, const std::string& msg)
{
	spdlog::get(std::string{ loggerName })->log(spdlog::source_loc{ loc.file_name(), static_cast<int>(loc.line()), loc.function_name() },
								 (spdlog::level::level_enum)logLevel,
								 msg);
}

}
