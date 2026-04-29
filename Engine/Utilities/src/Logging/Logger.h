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

class Logger
{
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

	constexpr LoggerFunction(std::string_view loggerName) noexcept
		: m_LoggerName{ loggerName }
	{
	}

	template<typename S, typename... Args>
		requires std::convertible_to<const S&, std::format_string<Args...>>
	void operator()(const S& s,
					std::source_location loc = std::source_location::current(),
					Args&&... args) const
	{
		if constexpr (IsLogLevelEnabled<Level>())
		{
			Logger::log(std::to_underlying(Level),
						m_LoggerName,
						loc,
						s,
						std::forward<Args>(args)...);
		}
	}
};

} // lumine
