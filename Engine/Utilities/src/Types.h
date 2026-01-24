#pragma once

#include <string_view>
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
    OK = 0,
    NO_SUPPORTED_PLATFORM = 1,
    CREATE_FAILED = 2,
    NOT_FOUND = 3,
    INVALID_PARAM = 4
};


struct ErrorStatus {
    ErrorCode code;
    std::string_view message;
};


template<typename T>
using Expected = std::expected<T, ErrorStatus>;


using Unexpected = std::unexpected<ErrorStatus>;

}
