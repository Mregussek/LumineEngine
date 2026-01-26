#pragma once

#include <string>

#include "Types.h"
#include "WindowEvent.h"
#include "Platform/Platform.h"


namespace lumine::window
{

struct WindowDesc
{
	std::string nameId{ "" };
	std::string title{ "" };
	std::string iconPath{ "" };

	u32 width{ 1600 };
	u32 height{ 900 };

	bool resizable{ false };
	bool minimizable{ false };
};


class IWindow {
public:

	virtual ~IWindow() = default;

public:

	virtual Expected<void> Create(const WindowDesc& desc) = 0;
	virtual void Destroy() = 0;
	virtual void Close() = 0;

    virtual std::pair<u32, u32> GetSize() const = 0;
    virtual std::pair<i32, i32> GetPosition() const = 0;
    virtual void SetSize(u32 width, u32 height) = 0;
    virtual void SetPosition(i32 x, i32 y) = 0;
    virtual void SetTitle(const std::string& title) = 0;

    virtual void PollEvents() = 0;
    virtual bool HasPendingEvents() const = 0;
    virtual WindowEvent GetNextEvent() = 0;

    virtual platform::PlatformHandleVariant GetPlatformHandle() const = 0;
    virtual platform::PlatformType GetPlatformType() const = 0;

};

}
