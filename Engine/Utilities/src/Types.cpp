
#include "Types.h"


namespace lumine
{

constexpr bool IsReadMode(AccessMode mode) noexcept
{
    return (static_cast<u8>(mode) & static_cast<u8>(AccessMode::Read)) != 0;
}


constexpr bool IsWriteMode(AccessMode mode) noexcept
{
    return (static_cast<u8>(mode) & static_cast<u8>(AccessMode::Write)) != 0;
}

}