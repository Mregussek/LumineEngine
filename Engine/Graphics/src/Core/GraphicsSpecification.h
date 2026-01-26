#pragma once

#include "Types.h"
#include "Platform/Platform.h"


namespace lumine::graphics
{

enum class EFormat
{
	Undefined = 0,
	R8G8B8A8_UNORM
};


struct GraphicsSpecification
{ 
	platform::PlatformHandleVariant windowHandle{};
	u32 windowWidth{ 0 };
	u32 windowHeight{ 0 };

	u32 swapchainBackBufferCount{ 3 };
	EFormat swapchainFormat{ EFormat::R8G8B8A8_UNORM };
};

}
