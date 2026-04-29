#pragma once

#include "IFile.h"
#include "../Path.h"

#include <memory>


namespace lumine::vfs
{


class PhysicalFile final : public IFile
{
public:

	explicit PhysicalFile(const Path& path, AccessMode mode);
	~PhysicalFile() override;

	// Delete copy semantics
	PhysicalFile(const PhysicalFile&) = delete;
	PhysicalFile& operator=(const PhysicalFile&) = delete;

    // Define move semantics
	PhysicalFile(PhysicalFile&& other) noexcept;
	PhysicalFile& operator=(PhysicalFile&& other) noexcept;

public:

    size_t Read(void* buffer, size_t size) override;
    size_t Write(const void* buffer, size_t size) override;
    bool Seek(size_t position) override;
    size_t Tell() const override;
    size_t Size() const override;

    [[nodiscard]] bool IsValid() const noexcept override;
    [[nodiscard]] bool IsReadable() const noexcept override;
    [[nodiscard]] bool IsWritable() const noexcept override;

private:

    std::unique_ptr<IFile> m_pImpl;

};

}
