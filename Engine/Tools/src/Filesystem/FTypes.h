#pragma once

#include "Types.h"


namespace lumine::vfs
{

enum class FileErrorCode : u8 {
    None = 0,
    NotFound,
    AccessDenied,
    InvalidPath,
    IOError,
    ArchiveCorrupted
};


struct FileErrorStatus
{
    std::string context{};
    std::error_code systemError{};
    FileErrorCode code{ FileErrorCode::None };
}


template<typename T>
using FileExpected = std::expected<T, FileErrorStatus>;


using FileUnexpected = std::unexpected<FileErrorStatus>;

}
