#pragma once

#include "../IFile.h"


namespace lumine::vfs
{

class MemoryMappedFile final : public IFile {
public:
    explicit MemoryMappedFile(const Path& path, AccessMode mode = AccessMode::Read);
    
    [[nodiscard]] std::span<const std::byte> Data() const noexcept;
    [[nodiscard]] std::span<const std::byte> View(size_t offset, size_t size) const;
    
private:
#ifdef LUMINE_WIN64
    HANDLE m_FileHandle = INVALID_HANDLE_VALUE;
    HANDLE m_Mapping = nullptr;
#else
    int m_Fd = -1;
#endif
    void* m_Data = nullptr;
    size_t m_Size = 0;
};

}