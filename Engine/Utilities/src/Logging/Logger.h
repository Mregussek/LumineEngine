#pragma once

#include <format>
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "Types.h"
#include "Logging/Config.h"


namespace lumine
{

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


class Logger
{
	template<LogLevel>
	friend struct LoggerFunction;

public:

	static void create(const char* loggerName);

	template<typename... Args>
	static void log(u8 logLevel,
					std::string_view loggerName,
					std::source_location loc,
					std::format_string<Args...> fmt,
					Args&&... args)
	{
		const std::string formatted = std::format(fmt, std::forward<Args>(args)...);
		log2(logLevel, loggerName, loc, formatted);
	}

private:

	static void log2(u8 logLevel, std::string_view loggerName, std::source_location loc, const std::string& msg);

};


template<LogLevel Level>
struct LoggerFunction
{
	std::string_view m_LoggerName = "Default";

	constexpr LoggerFunction(std::string_view loggerName)
		: m_LoggerName{ loggerName }
	{
	}

	template<typename... Args>
	void operator()(LogFormat<std::type_identity_t<Args>...> fmt,
					Args&&... args) const
	{
		if constexpr (IsLogLevelEnabled<Level>())
		{
			Logger::log(std::to_underlying(Level),
						m_LoggerName,
						fmt.loc,
						fmt.fmt,
						std::forward<Args>(args)...);
		}
	}
};

} // lumine
