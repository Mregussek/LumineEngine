#pragma once

#include "Types.h"


namespace lumine::vfs
{

class IFile {
public:

    virtual ~IFile() = default;

    virtual size_t Read(void* buffer, size_t size) = 0;
    virtual size_t Write(const void* buffer, size_t size) = 0;
    virtual bool Seek(size_t position) = 0;
    virtual size_t Tell() const = 0;
    virtual size_t Size() const = 0;

    [[nodiscard]] virtual bool IsValid() const noexcept = 0;
    [[nodiscard]] virtual bool IsReadable() const noexcept = 0;
    [[nodiscard]] virtual bool IsWritable() const noexcept = 0;

    template<typename T>
    requires std::is_trivially_copyable_v<T>
    size_t Read(T& value) {
        return Read(&value, sizeof(T));
    }

    template<typename T>
    requires std::is_trivially_copyable_v<T>
    size_t Write(const T& value) {
        return Write(&value, sizeof(T));
    }

    [[nodiscard]] std::vector<u8> ReadAll();
    [[nodiscard]] std::string ReadString();

};

}
