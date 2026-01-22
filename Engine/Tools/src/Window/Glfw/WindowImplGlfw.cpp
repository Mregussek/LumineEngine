
#if LUMINE_WIN64
	#define GLFW_EXPOSE_NATIVE_WIN32
#endif
#include "WindowImplGlfw.h"
#include "LoggerTools.h"
#include "Types.h"
#include "Window/WindowEvent.h"
#include "Filesystem/Path.h"

#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <stb_image.h>


namespace lumine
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

	bool Load(const char* path)
	{
		m_Loaded = false;
		if (not Path::Exists(Path{ path }))
		{
			LoggerTools::error("Not existing icon path: {}", path);
			return m_Loaded;
		}

		int width{ 0 }, height{ 0 };
		m_pPixels = stbi_load(path, &width, &height, nullptr, 4);
		if (not m_pPixels) {
			LoggerTools::error("Failed to load window icon! path: {} width {} height {}", path, width, height);
			return m_Loaded;
		}

		m_GlfwImage.width = width;
		m_GlfwImage.height = height;
		m_GlfwImage.pixels = m_pPixels;

		m_Loaded = true;
		LoggerTools::trace("Loaded window icon: {}", path);
		return m_Loaded;
	}

	GLFWimage* GetData() { return &m_GlfwImage; }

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


}


namespace lumine
{

WindowImplGlfw::~WindowImplGlfw()
{
	Destroy();
}


Expected<void> WindowImplGlfw::Create(const WindowDescription& description)
{
	LoggerTools::trace("Creating");
	m_Desc = description;

	glfwSetErrorCallback(ErrorCallback);

	i32 initialized = glfwInit();
	if (not initialized)
	{
		LoggerTools::critical("{}", "Cannot initialize glfw!");
		return std::unexpected(ErrorStatus{
				 .code = ErrorCode::CREATE_FAILED,
				 .message = "Cannot initialize glfw!"
			});
	}

	glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
	glfwWindowHint(GLFW_RESIZABLE, m_Desc.resizable ? GLFW_TRUE : GLFW_FALSE);

	m_pWindow = std::unique_ptr<GLFWwindow, GLFWwindowDeleter>(
		glfwCreateWindow(m_Desc.width, m_Desc.height, m_Desc.title.c_str(), nullptr, nullptr)
	);

	Icon icon{};
	bool loaded = icon.Load(m_Desc.iconPath.c_str());
	if (loaded)
	{
		glfwSetWindowIcon(m_pWindow.get(), 1, icon.GetData());
	}
	
	// glfwSetCursorPosCallback(m_pWindow.get(), CursorPosCallback);
	// glfwSetMouseButtonCallback(m_pWindow.get(), MouseButtonCallback);
	// glfwSetKeyCallback(m_pWindow.get(), KeyboardButtonCallback);
	// glfwSetScrollCallback(m_pWindow.get(), ScrollCallback);
	// glfwSetInputMode(m_pWindow.get(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);

	m_Events.reserve(10);

	m_Created = true;
	LoggerTools::debug("Created, id: {} title: {} iconPath: {}", m_Desc.nameId, m_Desc.title, m_Desc.iconPath);
}


void WindowImplGlfw::Destroy()
{
	LoggerTools::trace("Destroying");

	if (m_Created)
	{
		Close();
		m_pWindow.reset();
		m_Events.clear();
		glfwTerminate();
	}

	m_Created = false;
	LoggerTools::debug("Destroyed");
}


void WindowImplGlfw::Close()
{
	glfwSetWindowShouldClose(m_pWindow.get(), GLFW_TRUE);
	LoggerTools::trace("Closed");
}


void WindowImplGlfw::Update()
{
	glfwPollEvents();

	if (glfwWindowShouldClose(m_pWindow.get()))
	{
		WindowEvent& addedEvent = m_Events.emplace_back();
		addedEvent.m_Type = WindowEventType::CLOSE;
	}
}


bool WindowImplGlfw::HasPendingEvents() const
{
	return not m_Events.empty();
}


WindowEvent WindowImplGlfw::GetNextEvent()
{
	WindowEvent event = m_Events.back();
	m_Events.pop_back();
	return event;
}


WindowRawHandle WindowImplGlfw::GetRawHandle() const
{
#if LUMINE_WIN64
	return WindowRawHandle{ .hwnd = glfwGetWin32Window(m_pWindow.get()) };
#else
	#error "Unsupported platform!"
#endif
}

}
