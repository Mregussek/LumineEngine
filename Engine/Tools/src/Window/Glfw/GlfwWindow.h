#pragma once

#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include <vector>
#include <memory>

#include "Window/IWindow.h"
#include "Window/WindowEvent.h"
#include "Platform/Platform.h"


namespace lumine::window
{

class GlfwWindow : public IWindow
{

	struct GLFWwindowDeleter
	{
		void operator()(GLFWwindow* pPointer)
		{
			glfwDestroyWindow(pPointer);
		}
	};

public:

	~GlfwWindow();

public:

	Expected<void> Create(const WindowDesc& desc) override;
	void Destroy() override;
	void Close() override;

    [[nodiscard]] std::pair<u32, u32> GetSize() const override;
    [[nodiscard]] std::pair<i32, i32> GetPosition() const override;
    void SetSize(u32 width, u32 height) override;
    void SetPosition(i32 x, i32 y) override;
    void SetTitle(const std::string& title) override;

	void PollEvents() override;
	[[nodiscard]] bool HasPendingEvents() const override;
	[[nodiscard]] WindowEvent GetNextEvent() override;

    [[nodiscard]] platform::PlatformHandle GetPlatformHandle() const override;
    [[nodiscard]] platform::PlatformType GetPlatformType() const override;

private:

	std::unique_ptr<GLFWwindow, GLFWwindowDeleter> m_pWindow{};
	std::vector<WindowEvent> m_Events{};
	platform::PlatformHandle m_Platform{};
	platform::PlatformType m_PlatformType{};

};

}
