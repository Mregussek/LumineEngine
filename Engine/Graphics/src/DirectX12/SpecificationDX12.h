#pragma once

#include <dxgi1_6.h>

#include "GraphicsSpecification.h"


namespace lumine::graphics::dx12
{

class SpecificationAdapterDX12
{
public:

	[[nodiscard]] static DXGI_FORMAT Format(EFormat format);

};

}
