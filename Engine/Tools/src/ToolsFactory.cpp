
module;

#include <memory>

module ToolsFactory;

import LoggerTools;
import WindowImplCross;
import WindowImplGlfw;


namespace lumine
{

ToolsFactory::~ToolsFactory()
{
	Close();
}


void ToolsFactory::Initialize()
{
	LoggerTools::create();
	LoggerTools::trace("Initializing");

	LoggerTools::debug("Initialized");
}


void ToolsFactory::Close()
{
	LoggerTools::trace("Closing");

	LoggerTools::debug("Closed");
}


std::shared_ptr<IWindow> ToolsFactory::CreateWindow() const
{
	return std::make_shared<WindowImplGlfw>();
}

}
