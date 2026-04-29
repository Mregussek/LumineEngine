#pragma once

#include <unordered_map>

#include "Types.h"


namespace lumine::vfs
{

class VirtualFileSystem final {
public:

    void Mount(PathDomain domain, std::filesystem::path physicalPath);
    void Unmount(PathDomain domain, const std::filesystem::path& physicalPath);

    [[nodiscard]] FileResult<Path> Resolve(PathDomain domain, std::string_view relativePath) const;
    [[nodiscard]] FileResult<std::unique_ptr<IFile>> OpenRead(const Path& path) const;
    [[nodiscard]] FileResult<std::unique_ptr<IFile>> OpenWrite(const Path& path);

    [[nodiscard]] std::future<FileResult<std::vector<u8>>> ReadAsync(const Path& path) const;

private:

    struct MountPoint {
        std::filesystem::path physicalPath;
        std::unique_ptr<IFile> pFile;
    };

    // mutable std::shared_mutex m_Mutex;
    std::unordered_map<PathDomain, std::vector<MountPoint>> m_MountPoints;

};

}
