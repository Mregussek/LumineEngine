#include "Context/ContextVk.h"
#include "LoggerVk.h"

#define VOLK_IMPLEMENTATION
#include <volk.h>


namespace lumine::graphics::vk
{

void ContextVk::Create()
{
	VkResult result = volkInitialize();
	VKTRACE("Created");
}

void ContextVk::Destroy()
{
	VKTRACE("Destroyed");
}

}
