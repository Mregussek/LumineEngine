#include "ToolsFactory.h"
#include "LoggerTools.h"
#include "Window/Glfw/GlfwWindow.h"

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


Expected<std::shared_ptr<window::IWindow>> ToolsFactory::BuildWindow(const window::WindowDesc& desc) const
{
	auto pWindow = std::make_shared<window::GlfwWindow>();
	Expected<void> result = pWindow->Create(desc);
	if (!result)
	{
		LoggerTools::error("Failed to create window: {}", result.error().message);
		return Unexpected(ErrorStatus{
				.code = ErrorCode::CreateFailed,
				.message = result.error().message
			});
	}
	return pWindow;
}

}
