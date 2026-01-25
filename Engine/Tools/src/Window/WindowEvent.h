#pragma once

#include <variant>

#include "Types.h"


namespace lumine::window
{

enum class WindowEventType : u8
{
	None,
	Close,
	Resize
};


struct ResizeEventData { u32 width, height; };
struct MoveEventData { i32 x, y; };
struct FocusEventData { bool gained; };


struct WindowEvent
{
    WindowEventType type;
    u64 timestamp;

    std::variant<
        std::monostate,
        ResizeEventData,
        MoveEventData,
        FocusEventData
    > data;
};

}
