#include "ToolsFactory.h"
#include "Window/IWindow.h"
#include "Filesystem/Path.h"
#include "GraphicsFactory.h"
#include "GraphicsSpecification.h"
#include "Types.h"

#include <memory>
#include <iostream>

using namespace lumine;
using namespace lumine::graphics;


constexpr static EBackendType GetBackendType()
{
	if constexpr (LUMINE_USE_DIRECTX12)
	{
		return EBackendType::DirectX12;
	}
	return EBackendType::Vulkan;
}


struct
{
	u32 width{ 1600 };
	u32 height{ 900 };
	EFormat swapchainFormat{ EFormat::R8G8B8A8_UNORM };
	u32 backBufferCount{ 3 };
} SandboxSettings;


class SandboxBase
{
public:

	bool Initialize()
	{
		bool bToolsFactoryInitialized = m_ToolsFactory.Initialize();
		if (not bToolsFactoryInitialized)
		{
			std::cerr << "Failed to initialize ToolsFactory\n";
			return false;
		}

		Path iconPath({ "Media", "lumine.png" });
		WindowDescription windowDesc{
			.width = SandboxSettings.width,
			.height = SandboxSettings.height,
			.nameId = "LumineSandboxID",
			.title = "LumineSandbox",
			.iconPath = iconPath,
			.resizable = false,
			.minimizable = false
		};

		Expected<std::shared_ptr<IWindow>> expectedWindow = m_ToolsFactory.BuildWindow(windowDesc);
		if (!expectedWindow) {
			std::cerr << "Failed to create window: " << expectedWindow.error().message << '\n';
			return false;
		}
		m_pWindow = std::move(*expectedWindow);

		m_GraphicsFactory.Initialize();

		Expected<std::unique_ptr<IGraphicsBackend>> expectedGraphicsApi = m_GraphicsFactory.CreateBackend(GetBackendType());
		if (!expectedGraphicsApi) {
			std::cerr << "Failed to create graphics API: " << expectedGraphicsApi.error().message << '\n';
			return false;
		}
		m_pGraphicsApi = std::move(*expectedGraphicsApi);

		GraphicsSpecification graphicsSpecs{
			.windowWidth = SandboxSettings.width,
			.windowHeight = SandboxSettings.height,
			.windowRawHandle = m_pWindow->GetRawHandle(),
			.swapchainFormat = SandboxSettings.swapchainFormat,
			.swapchainBackBufferCount = SandboxSettings.backBufferCount,
		};
		m_pGraphicsApi->Initialize(graphicsSpecs);
		return true;
	}

	void Run()
	{
		bool isRunning = true;
		while (isRunning)
		{
			m_pWindow->Update();

			while (m_pWindow->HasPendingEvents())
			{
				WindowEvent windowEvent = m_pWindow->GetNextEvent();

				if (windowEvent.IsClose())
				{
					isRunning = false;
				}
			}

			m_pGraphicsApi->Present();
		}
	}

	void Close()
	{
		m_pGraphicsApi->Close();
		m_ToolsFactory.Close();
	}

private:

	ToolsFactory m_ToolsFactory{};
	GraphicsFactory m_GraphicsFactory{};
	std::unique_ptr<IGraphicsBackend> m_pGraphicsApi{ nullptr };
	std::shared_ptr<IWindow> m_pWindow{ nullptr };

};


int main()
{
	SandboxBase sandbox{};
	bool bInitialized = sandbox.Initialize();
	if (not bInitialized)
	{
		return -1;
	}

	sandbox.Run();
	sandbox.Close();
}
