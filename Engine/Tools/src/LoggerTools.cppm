
module;

#include <type_traits>

export module LoggerTools;

import Logger;


#define LOGGER_TOOLS_FUNC_DEF(funcName)\
template<typename... Args>\
static void funcName(LogFormat<std::type_identity_t<Args>...> fmt,\
					 Args&&... args)\
{\
	Logger::funcName("Tools", fmt, std::forward<Args>(args)...);\
}


export namespace lumine
{

class LoggerTools
{
public:

	static void create() { Logger::create("Tools"); }

	LOGGER_TOOLS_FUNC_DEF(trace);
	LOGGER_TOOLS_FUNC_DEF(debug);
	LOGGER_TOOLS_FUNC_DEF(info);
	LOGGER_TOOLS_FUNC_DEF(warning);
	LOGGER_TOOLS_FUNC_DEF(error);
	LOGGER_TOOLS_FUNC_DEF(critical);

};

}
