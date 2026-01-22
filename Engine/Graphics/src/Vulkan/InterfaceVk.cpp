#include "InterfaceVk.h"
#include "LoggerVk.h"
#include "GraphicsSpecification.h"


namespace lumine::graphics::vk
{

void InterfaceVk::Initialize(const GraphicsSpecification& specs)
{
	LoggerVk::create();

	LoggerVk::debug("Initialized");
}


void InterfaceVk::Close()
{
	LoggerVk::debug("Closed");
}


void InterfaceVk::Present()
{

}

}
