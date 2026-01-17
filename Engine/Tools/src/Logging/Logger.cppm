
module;

#include <format>
#include <source_location>
#include <type_traits>
#include <utility>

#include "Types.h"

export module Logger;

import LoggerImpl;


export namespace lumine
{

enum class ELogLevel : u8 {
	Trace = 0,
	Debug = 1,
	Info = 2,
	Warning = 3,
	Error = 4,
	Critical = 5
};


template<typename... Args>
struct LogFormat
{
	std::format_string<Args...> fmt;
	std::source_location loc;

	template<typename S>
		requires std::convertible_to<const S&, std::format_string<Args...>>
	consteval LogFormat(
		const S& s,
		std::source_location loc = std::source_location::current()
	)
		: fmt{ s }, loc{ loc }
	{
	}
};


#define LOGGER_FUNC_DEF(funcName, logLevel)\
template<typename... Args>\
static void funcName(const char* loggerName,\
					 LogFormat<std::type_identity_t<Args>...> fmt,\
					 Args&&... args)\
{\
	LoggerImpl::log(std::to_underlying(logLevel), loggerName, fmt.loc, fmt.fmt, std::forward<Args>(args)...);\
}


class Logger
{
public:

	static void create(const char* loggerName)
	{
		LoggerImpl::create(loggerName);
	}

	LOGGER_FUNC_DEF(trace, ELogLevel::Trace);
	LOGGER_FUNC_DEF(debug, ELogLevel::Debug);
	LOGGER_FUNC_DEF(info, ELogLevel::Info);
	LOGGER_FUNC_DEF(warning, ELogLevel::Warning);
	LOGGER_FUNC_DEF(error, ELogLevel::Error);
	LOGGER_FUNC_DEF(critical, ELogLevel::Critical);

};

} // lumine
