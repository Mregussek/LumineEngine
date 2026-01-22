#pragma once

#include <memory>

#include "Types.h"
#include "GraphicsBackend.h"


namespace lumine::graphics
{

enum class EBackendType
{
	Vulkan = 1,
#if LUMINE_WIN64
	DirectX12 = 2,
#endif
};


class GraphicsFactory {
public:

	bool Initialize();

	[[nodiscard]] Expected< std::unique_ptr<IGraphicsBackend> > CreateBackend(EBackendType backendType) const;

};

}
