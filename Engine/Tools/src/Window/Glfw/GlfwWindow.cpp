
#include "GlfwWindow.h"

#include "LoggerTools.h"
#include "Types.h"
#include "Filesystem/Path.h"

#if LUMINE_WIN64
	#define GLFW_EXPOSE_NATIVE_WIN32
#endif
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <stb_image.h>


namespace lumine::window
{

static void ErrorCallback(int error, const char* description)
{
	LoggerTools::error("Error {}: {}", error, description);
}


class Icon
{
public:

	~Icon()
	{
		Free();
	}

	GLFWimage* GetData() { return &m_GlfwImage; }

public:

	static Expected<std::unique_ptr<Icon>> Load(const char* path)
	{
		auto pIcon = std::make_unique<Icon>();

		pIcon->m_Loaded = false;
		if (not Path::Exists(Path{ path }))
		{
			LoggerTools::error("Icon path does not exist: {}", path);
			return Unexpected{ErrorStatus{
				.code = ErrorCode::NotFound,
				.message = "Icon path does not exist"
			}};
		}

		i32 width{ 0 }, height{ 0 };
		pIcon->m_pPixels = stbi_load(path, &width, &height, nullptr, 4);
		if (not pIcon->m_pPixels) {
			LoggerTools::error("Failed to load window icon! path: {} width {} height {}", path, width, height);
			return Unexpected{ErrorStatus{
				.code = ErrorCode::LoadFailed,
				.message = "Failed to load window icon!"
			}};
		}

		pIcon->m_GlfwImage.width = width;
		pIcon->m_GlfwImage.height = height;
		pIcon->m_GlfwImage.pixels = pIcon->m_pPixels;

		pIcon->m_Loaded = true;
		LoggerTools::trace("Loaded window icon: {}", path);
		return pIcon;
	}

private:

	void Free()
	{
		if (m_Loaded)
		{
			stbi_image_free(m_pPixels);
			m_pPixels = nullptr;
			m_Loaded = false;
		}

		LoggerTools::trace("Window icon memory freed");
	}


	GLFWimage m_GlfwImage{};
	unsigned char* m_pPixels{ nullptr };
	bool m_Loaded{ false };

};


struct GlfwWindow::Impl
{
    struct GLFWwindowDeleter
    {
        void operator()(GLFWwindow* pPointer)
        {
            if (pPointer) {
                glfwDestroyWindow(pPointer);
            }
        }
    };

    std::unique_ptr<GLFWwindow, GLFWwindowDeleter> pWindow{};
};


GlfwWindow::GlfwWindow() = default;


GlfwWindow::~GlfwWindow()
{
	Destroy();
}


Expected<void> GlfwWindow::Create(const WindowDesc& desc)
{
	LoggerTools::trace("Creating");

	m_pImpl = std::make_unique<Impl>();

	glfwSetErrorCallback(ErrorCallback);

	const i32 initialized = glfwInit();
	if (not initialized)
	{
		const char* errorMsg{ "Cannot initialize glfw!" };
		LoggerTools::critical("{}", errorMsg);
		return Unexpected(ErrorStatus{
				.code = ErrorCode::CreateFailed,
				.message = errorMsg
			});
	}

	glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
	glfwWindowHint(GLFW_RESIZABLE, desc.resizable ? GLFW_TRUE : GLFW_FALSE);

	m_pImpl->pWindow = std::unique_ptr<GLFWwindow, Impl::GLFWwindowDeleter>(
		glfwCreateWindow(desc.width, desc.height, desc.title.c_str(), nullptr, nullptr)
	);

	if (Expected<std::unique_ptr<Icon>> pIcon = Icon::Load(desc.iconPath.c_str()); pIcon)
	{
		glfwSetWindowIcon(m_pImpl->pWindow.get(), 1, (*pIcon)->GetData());
	}

	if constexpr (LUMINE_WIN64)
	{
		m_PlatformHandle = platform::WindowsHandle{
			.hwnd = glfwGetWin32Window(m_pImpl->pWindow.get())
		};
		m_PlatformType = platform::PlatformType::Windows;
	}
	else
	{
		return Unexpected(ErrorStatus{
			.code = ErrorCode::NoSupportedPlatform,
			.message = "No supported platform!"
		});
	}

	// glfwSetCursorPosCallback(m_pWindow.get(), CursorPosCallback);
	// glfwSetMouseButtonCallback(m_pWindow.get(), MouseButtonCallback);
	// glfwSetKeyCallback(m_pWindow.get(), KeyboardButtonCallback);
	// glfwSetScrollCallback(m_pWindow.get(), ScrollCallback);
	// glfwSetInputMode(m_pWindow.get(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);

	m_Events.reserve(30);

	LoggerTools::debug("Created, id: {} title: {} iconPath: {}", desc.nameId, desc.title, desc.iconPath);
	return Expected<void>{};
}


void GlfwWindow::Destroy()
{
	LoggerTools::trace("Destroying");

	Close();
	m_pImpl->pWindow.reset();
	m_Events.clear();
	m_Events.shrink_to_fit();
	glfwTerminate();

	LoggerTools::debug("Destroyed");
}


void GlfwWindow::Close()
{
	if (m_pImpl and m_pImpl->pWindow)
	{
		glfwSetWindowShouldClose(m_pImpl->pWindow.get(), GLFW_TRUE);
	}
	LoggerTools::trace("Closed");
}


std::pair<u32, u32> GlfwWindow::GetSize() const
{
	if (not m_pImpl or not m_pImpl->pWindow)
	{
		return { 0, 0 };
	}

	i32 width{ 0 }, height{ 0 };
	glfwGetWindowSize(m_pImpl->pWindow.get(), &width, &height);
	return {static_cast<u32>(width), static_cast<u32>(height)};
}


std::pair<i32, i32> GlfwWindow::GetPosition() const
{
	if (not m_pImpl or not m_pImpl->pWindow)
	{
		return { 0, 0 };
	}

	i32 xPos{ 0 }, yPos{ 0 };
	glfwGetWindowPos(m_pImpl->pWindow.get(), &xPos, &yPos);
	return {xPos, yPos};
}


void GlfwWindow::SetSize(u32 width, u32 height)
{
	if (not m_pImpl or not m_pImpl->pWindow)
	{
		LoggerTools::warning("Cannot set size: Window not initialized");
		return;
	}

	glfwSetWindowSize(m_pImpl->pWindow.get(), static_cast<i32>(width), static_cast<i32>(height));
	LoggerTools::trace("Window size set to {}x{}", width, height);
}


void GlfwWindow::SetPosition(i32 x, i32 y)
{
	if (not m_pImpl or not m_pImpl->pWindow)
	{
		LoggerTools::warning("Cannot set position: Window not initialized");
		return;
	}

	glfwSetWindowPos(m_pImpl->pWindow.get(), x, y);
	LoggerTools::trace("Window position set to ({}, {})", x, y);
}


void GlfwWindow::SetTitle(const std::string& title)
{
	if (not m_pImpl or not m_pImpl->pWindow)
	{
		LoggerTools::warning("Cannot set title: Window not initialized");
		return;
	}

	glfwSetWindowTitle(m_pImpl->pWindow.get(), title.c_str());
	LoggerTools::trace("Window title set to: {}", title);
}


void GlfwWindow::PollEvents()
{
	glfwPollEvents();

	if (glfwWindowShouldClose(m_pImpl->pWindow.get()))
	{
		WindowEvent& event = m_Events.emplace_back();
		event.type = WindowEventType::Close;
	}
}


bool GlfwWindow::HasPendingEvents() const
{
	return not m_Events.empty();
}


WindowEvent GlfwWindow::GetNextEvent()
{
	WindowEvent event = m_Events.back();
	m_Events.pop_back();
	return event;
}


platform::PlatformHandleVariant GlfwWindow::GetPlatformHandle() const
{
	return m_PlatformHandle;
}


platform::PlatformType GlfwWindow::GetPlatformType() const
{
	return m_PlatformType;
}

}
