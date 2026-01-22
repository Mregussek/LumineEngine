#include "ToolsFactory.h"
#include "LoggerTools.h"
#include "Window/Cross/WindowImplCross.h"
#include "Window/Glfw/WindowImplGlfw.h"

#include <memory>


namespace lumine
{

ToolsFactory::~ToolsFactory()
{
	Close();
}


bool ToolsFactory::Initialize()
{
	LoggerTools::create();
	LoggerTools::trace("Initializing");

	LoggerTools::debug("Initialized");
	return true;
}


void ToolsFactory::Close()
{
	LoggerTools::trace("Closing");

	LoggerTools::debug("Closed");
}


Expected< std::shared_ptr<IWindow> > ToolsFactory::BuildWindow(const WindowDescription& description) const
{
	auto pWindow = std::make_shared<WindowImplGlfw>();
	Expected<void> result = pWindow->Create(description);
	if (!result)
	{
		LoggerTools::error("Failed to create window: {}", result.error().message);
		return std::unexpected(ErrorStatus{
				.code = ErrorCode::CREATE_FAILED,
				.message = result.error().message
			});
	}
	return pWindow;
}

}
