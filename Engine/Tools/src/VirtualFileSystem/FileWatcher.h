#pragma once

#include "Path.h"


namespace lumine::vfs
{

enum class FileAction : u8
{
    Modified,
    Created,
    Deleted,
    Renamed
};


using WatchHandle = u64;


class FileWatcher {
public:
    using Callback = std::function<void(const Path&, FileAction)>;

    [[nodiscard]] WatchHandle Watch(const Path& path, Callback callback);
    void Unwatch(WatchHandle handle);
    void PollEvents();  // Call from main thread

private:

#ifdef LUMINE_WIN64
    // Use ReadDirectoryChangesW with IOCP
    void* m_CompletionPort = nullptr;
#elif defined(__linux__)
    int m_InotifyFd = -1;
#endif
};

}
