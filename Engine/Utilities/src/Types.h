#pragma once

#include <expected>


namespace lumine
{

using i8  = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;

using u8  = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

using f32 = float;
using f64 = double;

using b8  = u8;
using b32 = u32;


static_assert(sizeof(f32) == 4);
static_assert(sizeof(f64) == 8);

static_assert(sizeof(u8)  == 1);
static_assert(sizeof(u16) == 2);
static_assert(sizeof(u32) == 4);
static_assert(sizeof(u64) == 8);

static_assert(sizeof(i8)  == 1);
static_assert(sizeof(i16) == 2);
static_assert(sizeof(i32) == 4);
static_assert(sizeof(i64) == 8);


enum class ErrorCode : u8
{
    Ok = 0,

    // General
    InvalidParam,

    // Platform Operations
    NoSupportedPlatform,
    CreateFailed,
    LoadFailed,

    // File Operations
    FileNotFound,
    AccessDenied,
    InvalidPath,
    IOError,
    ArchiveCorrupted
};


using Result = std::expected<void, ErrorCode>;

template<typename T>
using Expected = std::expected<T, ErrorCode>;

using Unexpected = std::unexpected<ErrorCode>;


enum class AccessMode : u8 {
    None        = 0b00,
    Read        = 0b01,
    Write       = 0b10,
    ReadWrite   = 0b11
};


[[nodiscard]] constexpr bool IsReadMode(AccessMode mode) noexcept;

[[nodiscard]] constexpr bool IsWriteMode(AccessMode mode) noexcept;


static_assert(sizeof(AccessMode) == 1);
static_assert(IsReadMode(AccessMode::Read));
static_assert(IsReadMode(AccessMode::ReadWrite));
static_assert(not IsReadMode(AccessMode::Write));
static_assert(not IsReadMode(AccessMode::None));
static_assert(IsWriteMode(AccessMode::Write));
static_assert(IsWriteMode(AccessMode::ReadWrite));
static_assert(not IsWriteMode(AccessMode::Read));
static_assert(not IsWriteMode(AccessMode::None));

}
