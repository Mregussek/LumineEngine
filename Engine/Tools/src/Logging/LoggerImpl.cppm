
module;

#include <format>
#include <source_location>

#include "Types.h"

export module LoggerImpl;


export namespace lumine
{

class LoggerImpl
{
public:

	static void create(const char* loggerName);

	template<typename... Args>
	static void log(u8 logLevel,
					const char* loggerName,
					std::source_location loc,
					std::format_string<Args...> fmt,
					Args&&... args)
	{
		const std::string formatted = std::format(fmt, std::forward<Args>(args)...);
		log2(logLevel, loggerName, loc, formatted);
	}

	static void log2(u8 logLevel, const char* loggerName, std::source_location loc, const std::string& msg);

};

} // lumine
