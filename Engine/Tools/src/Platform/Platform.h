#pragma once

#if LUMINE_WIN64
	#include <Windows.h>
#else
    #error "Unsupported platform for Platform.h"
#endif

#include <variant>

#include "Types.h"


namespace lumine::platform
{

enum class PlatformType : u8
{
    Windows,
    LinuxX11,
    LinuxWayland
};

enum class GraphicsAPI : u8
{
    DirectX12,
    Vulkan
};


struct WindowsHandle
{
#if LUMINE_WIN64
    HWND hwnd{ nullptr };
    HINSTANCE hinstance{ nullptr };
#endif
};


struct LinuxX11Handle
{
    // xcb_connection_t* xcb_connection{ nullptr };
    // xcb_window_t xcb_window{ 0 };
};


struct LinuxWaylandHandle
{
    // wl_surface* wayland_surface{ nullptr };
    // wl_display* wayland_display{ nullptr };
};


using PlatformHandleVariant =
    std::variant<
        std::monostate,
        WindowsHandle,
        LinuxX11Handle,
        LinuxWaylandHandle
    >;


ErrorCode GetLastError();


}
