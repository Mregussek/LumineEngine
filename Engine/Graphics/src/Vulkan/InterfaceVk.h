#pragma once

#include "GraphicsSpecification.h"


namespace lumine::graphics::vk
{

class InterfaceVk {
public:

	void Initialize(const GraphicsSpecification& specs);
	void Close();

	void Present();

};

}
