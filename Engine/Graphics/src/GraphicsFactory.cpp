#include "GraphicsFactory.h"
#include "Types.h"
#include "LoggerGraphics.h"
#include "GraphicsBackend.h"

#include <memory>


namespace lumine::graphics
{

bool GraphicsFactory::Initialize()
{
	LoggerGraphics::create();
	LoggerGraphics::debug("Initialized");
	return true;
}

Expected< std::unique_ptr<IGraphicsBackend> > GraphicsFactory::CreateBackend(EBackendType backendType) const
{
	if (backendType == EBackendType::DirectX12)
	{
		if constexpr (LUMINE_WIN64 and LUMINE_USE_DIRECTX12)
		{
			return std::make_unique<GraphicsBackendDX12>();
		}
		else
		{
			const char* msg = "DirectX12 is not supported on this platform.";
			LoggerGraphics::error("{}", msg);
			return std::unexpected(ErrorStatus{
					.code = ErrorCode::CREATE_FAILED,
					.message = msg
				});
		}
	}

	return std::make_unique<GraphicsBackendVk>();
}

}
