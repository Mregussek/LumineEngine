# Lumine Engine Filesystem Implementation Roadmap

**Version:** 1.0
**Last Updated:** January 27, 2026
**Target Timeline:** 16 weeks

This roadmap guides the implementation of a production-ready filesystem abstraction for the Lumine multi-threaded rendering engine (Vulkan/DX12).

---

## Table of Contents

1. [Current Implementation Status](#current-implementation-status)
2. [Architecture Overview](#architecture-overview)
3. [Phase 1: Foundation - Core VFS Completion](#phase-1-foundation---core-vfs-completion-week-1-2)
4. [Phase 2: Async I/O & Streaming](#phase-2-async-io--streaming-week-3-4)
5. [Phase 3: Resource Management](#phase-3-resource-management-week-5-6)
6. [Phase 4: Archive System](#phase-4-archive-system-week-7-8)
7. [Phase 5: Hot-Reloading & File Watching](#phase-5-hot-reloading--file-watching-week-9)
8. [Phase 6: Rendering Integration](#phase-6-rendering-integration-week-10-12)
9. [Phase 7: Optimization & Polish](#phase-7-optimization--polish-week-13-14)
10. [Phase 8: Testing & Documentation](#phase-8-testing--documentation-week-15-16)
11. [Critical Path (MVP)](#critical-path-mvp-for-rendering)
12. [File Creation Reference](#file-creation-reference)
13. [Dependencies](#dependencies-to-add)

---

## Current Implementation Status

### Existing Components

**Location:** `Engine/Tools/src/Filesystem/`

#### Completed Structures
- ✅ `Path` - Path abstraction with domain support and hashing
- ✅ `PathDomain` enum - Assets, Shaders, Cache, UserData, Temp, Absolute
- ✅ `IFile` interface - Abstract file operations
- ✅ `FileErrorStatus` - Modern error handling with `std::expected`
- ✅ `VirtualFileSystem` - Mount point architecture (skeleton)
- ✅ `MemoryMappedFile` - Header only, needs implementation

#### Incomplete/Stub Components
- ⚠️ `PhysicalFile` - Empty stub (Engine/Tools/src/Filesystem/FileImpl/PhysicalFile.h:9)
- ⚠️ `ArchiveFile` - Empty stub (Engine/Tools/src/Filesystem/FileImpl/ArchiveFile.h:9)
- ⚠️ `VirtualFileSystem` methods - Not implemented (Engine/Tools/src/Filesystem/VirtualFileSystem.cpp:7)
- ⚠️ Thread-safety - Mutex commented out (Engine/Tools/src/Filesystem/VirtualFileSystem.h:29)
- ⚠️ `FileWatcher` - Header only, needs implementation

#### Known Issues
- Missing semicolon in `FTypes.h:24` after `FileErrorStatus` struct
- Missing `FileResult<T>` typedef (currently uses `FileExpected<T>`)
- Missing `AccessMode` enum for MemoryMappedFile

---

## Architecture Overview

### Key Design Principles

1. **Virtual File System (VFS)** - Abstract physical file locations behind mount points
2. **Asynchronous Streaming** - Non-blocking I/O for large assets (textures, meshes)
3. **Resource Caching** - Prevent duplicate loads, enable hot-reloading
4. **Archive Support** - Pack assets into `.lpak` files for shipping
5. **Thread-Safety** - Support multi-threaded rendering (Vulkan/DX12 command buffer recording)

### Component Hierarchy

```
VirtualFileSystem
├── MountPoints (per PathDomain)
│   ├── PhysicalFile (development)
│   └── ArchiveFile (shipping)
├── StreamingManager
│   ├── Priority Queue
│   ├── ThreadPool (I/O workers)
│   └── Memory Budget Manager
└── ResourceCache
    ├── ResourceHandle<T> (reference counted)
    ├── LoaderRegistry
    └── LRU Eviction Policy
```

### Data Flow

```
User Request (Path)
    ↓
VirtualFileSystem::Resolve()
    ↓
[Cache Hit?] → ResourceCache → Return Handle
    ↓ (Cache Miss)
StreamingManager::StreamChunk()
    ↓
[Archive or Physical?]
    ├→ ArchiveFile::Decompress()
    └→ PhysicalFile::Read()
        ↓
ResourceLoader::Load()
    ↓
ResourceCache::Store()
    ↓
Return ResourceHandle<T>
```

---

## Phase 1: Foundation - Core VFS Completion (Week 1-2)

### 1.1 Complete Basic File Implementations

**Priority:** CRITICAL
**Estimated Time:** 1 week

#### Tasks

- [x] **Fix FTypes.h syntax errors**
  - **File:** `Engine/Tools/src/Filesystem/FTypes.h`
  - **Line 24:** Add missing semicolon after `FileErrorStatus` struct
  - **Add typedef:**
    ```cpp
    template<typename T>
    using FileResult = FileExpected<T>;
    ```

- [x] **Add AccessMode enum**
  - **File:** `Engine/Tools/src/Filesystem/FTypes.h`
  - **Location:** After `FileErrorCode` enum
  - **Code:**
    ```cpp
    enum class AccessMode : u8 {
        Read,
        Write,
        ReadWrite
    };
    ```

- [ ] **Implement PhysicalFile**
  - **Files:**
    - `Engine/Tools/src/Filesystem/FileImpl/PhysicalFile.h`
    - `Engine/Tools/src/Filesystem/FileImpl/PhysicalFile.cpp` (create)

  - **Header Changes:**
    ```cpp
    class PhysicalFile : public IFile {
    public:
        explicit PhysicalFile(const Path& path, AccessMode mode);
        ~PhysicalFile() override;

        size_t Read(void* buffer, size_t size) override;
        size_t Write(const void* buffer, size_t size) override;
        bool Seek(size_t position) override;
        size_t Tell() const override;
        size_t Size() const override;

        [[nodiscard]] bool IsValid() const noexcept override;
        [[nodiscard]] bool IsReadable() const noexcept override;
        [[nodiscard]] bool IsWritable() const noexcept override;

    private:
    #ifdef LUMINE_WIN64
        HANDLE m_FileHandle = INVALID_HANDLE_VALUE;
    #else
        FILE* m_File = nullptr;
    #endif
        AccessMode m_Mode;
        size_t m_Size = 0;
    };
    ```

  - **Implementation Requirements:**
    - RAII file handle management
    - Windows: Use `CreateFileW`, `ReadFile`, `WriteFile`, `SetFilePointer`
    - POSIX: Use `fopen`, `fread`, `fwrite`, `fseek`, `ftell`
    - Proper error handling using `FileErrorStatus`
    - Cache file size in constructor

- [ ] **Enable thread-safety in VirtualFileSystem**
  - **File:** `Engine/Tools/src/Filesystem/VirtualFileSystem.h`
  - **Line 29:** Uncomment `mutable std::shared_mutex m_Mutex;`
  - **Add to VirtualFileSystem.cpp:**
    - `std::shared_lock` for read operations (`Resolve`, `OpenRead`)
    - `std::unique_lock` for write operations (`Mount`, `Unmount`, `OpenWrite`)

#### Testing Checklist

- [ ] Create/read/write files successfully
- [ ] Test concurrent file access from 4+ threads
- [ ] Verify error handling for missing files
- [ ] Test file seeking and partial reads
- [ ] Measure read/write performance (baseline metrics)

#### Files Modified/Created

**Modified:**
- `Engine/Tools/src/Filesystem/FTypes.h`
- `Engine/Tools/src/Filesystem/FileImpl/PhysicalFile.h`
- `Engine/Tools/src/Filesystem/VirtualFileSystem.h`

**Created:**
- `Engine/Tools/src/Filesystem/FileImpl/PhysicalFile.cpp`

---

### 1.2 Implement VirtualFileSystem Core Methods

**Priority:** CRITICAL
**Estimated Time:** 1 week

#### Tasks

- [ ] **Implement Mount()**
  - **File:** `Engine/Tools/src/Filesystem/VirtualFileSystem.cpp`
  - **Requirements:**
    ```cpp
    void VirtualFileSystem::Mount(PathDomain domain, std::filesystem::path physicalPath) {
        std::unique_lock lock(m_Mutex);

        // Validate path exists
        if (!std::filesystem::exists(physicalPath)) {
            // Log error
            return;
        }

        // Create mount point
        MountPoint mp;
        mp.physicalPath = std::filesystem::canonical(physicalPath);
        mp.pFile = nullptr; // For archives, will be non-null

        // Add to front (highest priority)
        m_MountPoints[domain].insert(m_MountPoints[domain].begin(), std::move(mp));
    }
    ```

- [ ] **Implement Unmount()**
  - Remove mount point from vector
  - Close archive if applicable

- [ ] **Implement Resolve()**
  - **File:** `Engine/Tools/src/Filesystem/VirtualFileSystem.cpp`
  - **Requirements:**
    ```cpp
    FileResult<Path> VirtualFileSystem::Resolve(PathDomain domain, std::string_view relativePath) const {
        std::shared_lock lock(m_Mutex);

        auto it = m_MountPoints.find(domain);
        if (it == m_MountPoints.end() || it->second.empty()) {
            return FileUnexpected{FileErrorStatus{
                .context = "No mount points for domain",
                .code = FileErrorCode::NotFound
            }};
        }

        // Search mount points in order (priority)
        for (const auto& mp : it->second) {
            auto fullPath = mp.physicalPath / relativePath;
            if (std::filesystem::exists(fullPath)) {
                return Path(domain, std::string(relativePath));
            }
        }

        return FileUnexpected{FileErrorStatus{
            .context = std::format("File not found: {}", relativePath),
            .code = FileErrorCode::NotFound
        }};
    }
    ```

- [ ] **Implement OpenRead()**
  - **Requirements:**
    - Use `Resolve()` to find file
    - Detect if archive or physical file
    - Create appropriate `IFile` implementation
    - Return `FileResult<std::unique_ptr<IFile>>`

- [ ] **Implement OpenWrite()**
  - Only supports physical files (not archives)
  - Create directories if needed
  - Return PhysicalFile with write access

- [ ] **Implement ReadAsync()**
  - **Temporary implementation (Phase 1):**
    ```cpp
    std::future<FileResult<std::vector<u8>>> VirtualFileSystem::ReadAsync(const Path& path) const {
        return std::async(std::launch::async, [this, path]() -> FileResult<std::vector<u8>> {
            auto fileResult = OpenRead(path);
            if (!fileResult) {
                return FileUnexpected{fileResult.error()};
            }

            auto& file = fileResult.value();
            return file->ReadAll();
        });
    }
    ```
  - **Note:** Will be replaced by StreamingManager in Phase 2

#### Testing Checklist

- [ ] Mount multiple directories to same domain
- [ ] Test path resolution priority (first mount wins)
- [ ] Verify async read completes correctly
- [ ] Test thread-safe concurrent mounts/resolves
- [ ] Measure resolve performance (<1μs per lookup)

#### Files Modified

- `Engine/Tools/src/Filesystem/VirtualFileSystem.cpp`
- `Engine/Tools/src/Filesystem/VirtualFileSystem.h` (if adding private helpers)

---

## Phase 2: Async I/O & Streaming (Week 3-4)

### 2.1 Create Threading Infrastructure

**Priority:** HIGH
**Estimated Time:** 3-4 days

#### Tasks

- [ ] **Create StreamingTypes.h**
  - **File:** `Engine/Tools/src/Filesystem/StreamingTypes.h`
  - **Contents:**
    ```cpp
    #pragma once

    #include "Types.h"
    #include "Path.h"
    #include <functional>

    namespace lumine::vfs {

    enum class StreamPriority : u8 {
        Critical,    // Currently needed for rendering
        High,        // Next frame
        Normal,      // Background loading
        Low          // Prefetch
    };

    struct StreamHandle {
        u64 id;
        bool IsValid() const { return id != 0; }
    };

    struct StreamRequest {
        Path path;
        size_t offset;
        size_t size;
        StreamPriority priority;
        u64 requestId;
        std::function<void(std::span<const u8>)> callback;

        bool operator<(const StreamRequest& other) const {
            return priority < other.priority; // Lower priority value = higher priority
        }
    };

    } // namespace lumine::vfs
    ```

- [ ] **Implement ThreadPool (if not already in codebase)**
  - **Files:**
    - `Engine/Utilities/src/Threading/ThreadPool.h`
    - `Engine/Utilities/src/Threading/ThreadPool.cpp`

  - **Features:**
    - Work queue with `std::queue<std::function<void()>>`
    - Worker threads (`std::thread`)
    - Submit task and get `std::future<T>`
    - Graceful shutdown in destructor
    - Optional: Work stealing for load balancing

  - **Simple Implementation:**
    ```cpp
    class ThreadPool {
    public:
        explicit ThreadPool(size_t numThreads);
        ~ThreadPool();

        template<typename F, typename... Args>
        auto Submit(F&& f, Args&&... args) -> std::future<decltype(f(args...))>;

    private:
        std::vector<std::thread> m_Workers;
        std::queue<std::function<void()>> m_Tasks;
        std::mutex m_QueueMutex;
        std::condition_variable m_Condition;
        bool m_Stop = false;
    };
    ```

- [ ] **Create JobHandle type (optional)**
  - **File:** `Engine/Utilities/src/Threading/JobSystem.h`
  - **Purpose:** Future integration with task-based parallelism
  - **Basic definition:**
    ```cpp
    struct JobHandle {
        u64 id;
        std::future<void> future;
    };
    ```

#### Files Created

- `Engine/Tools/src/Filesystem/StreamingTypes.h`
- `Engine/Utilities/src/Threading/ThreadPool.h`
- `Engine/Utilities/src/Threading/ThreadPool.cpp`
- (Optional) `Engine/Utilities/src/Threading/JobSystem.h`

---

### 2.2 Implement StreamingManager

**Priority:** HIGH
**Estimated Time:** 1 week

#### Tasks

- [ ] **Create StreamingManager class**
  - **Files:**
    - `Engine/Tools/src/Filesystem/StreamingManager.h`
    - `Engine/Tools/src/Filesystem/StreamingManager.cpp`

  - **Header Definition:**
    ```cpp
    #pragma once

    #include "StreamingTypes.h"
    #include "Path.h"
    #include "IFile.h"
    #include "../Threading/ThreadPool.h"
    #include <queue>
    #include <shared_mutex>

    namespace lumine::vfs {

    class VirtualFileSystem; // Forward declaration

    class StreamingManager {
    public:
        explicit StreamingManager(VirtualFileSystem& vfs, size_t numWorkers = 4);
        ~StreamingManager();

        // Non-blocking chunk loading
        std::future<std::span<const u8>> StreamChunk(
            const Path& path,
            size_t offset,
            size_t chunkSize,
            StreamPriority priority = StreamPriority::Normal
        );

        // Progressive loading with cancellation
        StreamHandle BeginStream(const Path& path, StreamPriority priority);
        void CancelStream(StreamHandle handle);

        // Memory budget management
        void SetMemoryBudget(size_t maxBytes);
        void EvictLRU(size_t bytesNeeded);

        // Statistics
        size_t GetCurrentMemoryUsage() const;
        size_t GetPendingRequestCount() const;

    private:
        void WorkerThread();
        StreamRequest PopHighestPriority();

        VirtualFileSystem& m_Vfs;
        ThreadPool m_IoThreadPool;

        std::priority_queue<StreamRequest> m_RequestQueue;
        std::shared_mutex m_QueueMutex;

        // Memory tracking
        size_t m_MemoryBudget = 512 * 1024 * 1024; // 512MB default
        std::atomic<size_t> m_CurrentMemoryUsage{0};

        // Request tracking
        std::atomic<u64> m_NextRequestId{1};
        std::unordered_map<u64, std::vector<u8>> m_ActiveBuffers;
        std::mutex m_BufferMutex;
    };

    } // namespace lumine::vfs
    ```

- [ ] **Implement core streaming methods**
  - **StreamChunk():**
    - Create `StreamRequest` with unique ID
    - Add to priority queue
    - Return `std::future` that resolves when data is loaded

  - **BeginStream():**
    - For large files that need progressive loading
    - Start background task to load in chunks
    - Return handle for cancellation

  - **CancelStream():**
    - Mark request as cancelled in queue
    - Clean up partial buffers

- [ ] **Implement memory budget management**
  - **SetMemoryBudget():** Update max allowed bytes
  - **EvictLRU():**
    - Track last access time for each loaded buffer
    - Free least recently used buffers to meet budget
    - Use `std::chrono::steady_clock` for timestamps

- [ ] **Integrate with VirtualFileSystem**
  - **Add member to VFS:**
    ```cpp
    class VirtualFileSystem {
        // ...
    private:
        std::unique_ptr<StreamingManager> m_StreamingManager;
    };
    ```

  - **Update VFS::ReadAsync():**
    ```cpp
    std::future<FileResult<std::vector<u8>>> VirtualFileSystem::ReadAsync(const Path& path) const {
        return m_StreamingManager->StreamChunk(path, 0, SIZE_MAX, StreamPriority::Normal);
    }
    ```

  - **Add Prefetch() method:**
    ```cpp
    void VirtualFileSystem::Prefetch(std::span<const Path> paths, StreamPriority priority) {
        for (const auto& path : paths) {
            m_StreamingManager->BeginStream(path, priority);
        }
    }
    ```

#### Testing Checklist

- [ ] Stream large file (100MB+) in 1MB chunks
- [ ] Test cancellation mid-stream
- [ ] Verify memory budget enforcement (load until budget exceeded)
- [ ] Test priority queue (Critical requests complete first)
- [ ] Measure streaming throughput (should saturate disk I/O)

#### Files Created

- `Engine/Tools/src/Filesystem/StreamingManager.h`
- `Engine/Tools/src/Filesystem/StreamingManager.cpp`

#### Files Modified

- `Engine/Tools/src/Filesystem/VirtualFileSystem.h` (add StreamingManager member)
- `Engine/Tools/src/Filesystem/VirtualFileSystem.cpp` (update ReadAsync, add Prefetch)

---

### 2.3 Enhance MemoryMappedFile

**Priority:** MEDIUM
**Estimated Time:** 2-3 days

#### Tasks

- [ ] **Create MemoryMappedFile.cpp**
  - **File:** `Engine/Tools/src/Filesystem/FileImpl/MemoryMappedFile.cpp`

  - **Constructor (Windows):**
    ```cpp
    MemoryMappedFile::MemoryMappedFile(const Path& path, AccessMode mode) {
        DWORD access = (mode == AccessMode::Read) ? GENERIC_READ : GENERIC_READ | GENERIC_WRITE;
        DWORD protection = (mode == AccessMode::Read) ? PAGE_READONLY : PAGE_READWRITE;
        DWORD mapAccess = (mode == AccessMode::Read) ? FILE_MAP_READ : FILE_MAP_ALL_ACCESS;

        m_FileHandle = CreateFileW(
            path.GetAbsolute().wstring().c_str(),
            access,
            FILE_SHARE_READ,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr
        );

        if (m_FileHandle == INVALID_HANDLE_VALUE) {
            // Handle error
            return;
        }

        LARGE_INTEGER fileSize;
        GetFileSizeEx(m_FileHandle, &fileSize);
        m_Size = static_cast<size_t>(fileSize.QuadPart);

        m_Mapping = CreateFileMappingW(m_FileHandle, nullptr, protection, 0, 0, nullptr);
        if (!m_Mapping) {
            CloseHandle(m_FileHandle);
            return;
        }

        m_Data = MapViewOfFile(m_Mapping, mapAccess, 0, 0, 0);
    }
    ```

  - **Constructor (POSIX):**
    ```cpp
    MemoryMappedFile::MemoryMappedFile(const Path& path, AccessMode mode) {
        int flags = (mode == AccessMode::Read) ? O_RDONLY : O_RDWR;
        int prot = (mode == AccessMode::Read) ? PROT_READ : PROT_READ | PROT_WRITE;

        m_Fd = open(path.GetAbsolute().c_str(), flags);
        if (m_Fd < 0) {
            return;
        }

        struct stat sb;
        fstat(m_Fd, &sb);
        m_Size = sb.st_size;

        m_Data = mmap(nullptr, m_Size, prot, MAP_PRIVATE, m_Fd, 0);
        if (m_Data == MAP_FAILED) {
            close(m_Fd);
            m_Data = nullptr;
        }
    }
    ```

  - **Destructor:**
    - Windows: `UnmapViewOfFile`, `CloseHandle(m_Mapping)`, `CloseHandle(m_FileHandle)`
    - POSIX: `munmap`, `close(m_Fd)`

- [ ] **Implement IFile interface methods**
  - **Read():** `memcpy` from mapped region
  - **Write():** `memcpy` to mapped region (if writable)
  - **Seek():** Update internal offset pointer
  - **Tell():** Return current offset
  - **Size():** Return `m_Size`

- [ ] **Implement View() method**
  - **Purpose:** Get sub-span without copying
  - **Implementation:**
    ```cpp
    std::span<const std::byte> MemoryMappedFile::View(size_t offset, size_t size) const {
        if (offset + size > m_Size) {
            throw std::out_of_range("View exceeds file size");
        }
        return std::span<const std::byte>(
            static_cast<const std::byte*>(m_Data) + offset,
            size
        );
    }
    ```

#### Use Cases

- Large OBJ file parsing (read-only mmap)
- Archive file loading (entire .lpak in memory)
- Shader file access (compiler reads from mapped region)

#### Testing Checklist

- [ ] Memory-map large file (500MB+)
- [ ] Verify View() returns correct sub-regions
- [ ] Test read/write modes
- [ ] Measure performance vs PhysicalFile for large sequential reads
- [ ] Test error handling for invalid paths

#### Files Created

- `Engine/Tools/src/Filesystem/FileImpl/MemoryMappedFile.cpp`

#### Files Modified

- `Engine/Tools/src/Filesystem/FileImpl/MemoryMappedFile.h` (add offset member for IFile methods)

---

## Phase 3: Resource Management (Week 5-6)

### 3.1 Implement Resource Cache

**Priority:** HIGH
**Estimated Time:** 1 week

#### Tasks

- [ ] **Create ResourceHandle.h**
  - **File:** `Engine/Tools/src/Resources/ResourceHandle.h`
  - **Contents:**
    ```cpp
    #pragma once

    #include "Types.h"
    #include "Filesystem/Path.h"
    #include <memory>

    namespace lumine::resources {

    template<typename TResource>
    class ResourceHandle {
    public:
        ResourceHandle() = default;

        explicit ResourceHandle(std::shared_ptr<TResource> ptr, vfs::Path path)
            : m_Ptr(std::move(ptr)), m_Path(std::move(path)) {}

        TResource* operator->() const { return m_Ptr.get(); }
        TResource& operator*() const { return *m_Ptr; }
        TResource* Get() const { return m_Ptr.get(); }

        bool IsValid() const { return m_Ptr != nullptr; }
        const vfs::Path& GetPath() const { return m_Path; }

        // Reference counting
        u32 UseCount() const { return m_Ptr.use_count(); }

    private:
        std::shared_ptr<TResource> m_Ptr;
        vfs::Path m_Path;  // For hot-reloading
    };

    } // namespace lumine::resources
    ```

- [ ] **Create ResourceCache class**
  - **Files:**
    - `Engine/Tools/src/Resources/ResourceCache.h`
    - `Engine/Tools/src/Resources/ResourceCache.cpp`

  - **Header Definition:**
    ```cpp
    #pragma once

    #include "ResourceHandle.h"
    #include "Filesystem/Path.h"
    #include <shared_mutex>
    #include <unordered_map>
    #include <chrono>

    namespace lumine::resources {

    class ResourceCache {
    public:
        ResourceCache() = default;

        template<typename T>
        ResourceHandle<T> Load(const vfs::Path& path);

        void Evict(const vfs::Path& path);
        void Clear();

        // Hot-reload support
        void MarkDirty(const vfs::Path& path);
        bool IsDirty(const vfs::Path& path) const;

        // Memory management
        void SetMemoryBudget(size_t maxBytes);
        void EvictLRU(size_t bytesNeeded);

        // Statistics
        struct Stats {
            u64 hits = 0;
            u64 misses = 0;
            size_t totalBytes = 0;
            u32 resourceCount = 0;
        };
        Stats GetStats() const;

    private:
        template<typename T>
        std::shared_ptr<T> LoadResourceImpl(const vfs::Path& path);

        struct CacheEntry {
            std::shared_ptr<void> data;
            std::chrono::steady_clock::time_point lastAccess;
            size_t sizeBytes;
            bool dirty = false;
        };

        mutable std::shared_mutex m_Mutex;
        std::unordered_map<uint64_t, CacheEntry> m_Cache; // key = path.Hash()

        size_t m_MemoryBudget = 1024 * 1024 * 1024; // 1GB default
        mutable Stats m_Stats;
    };

    } // namespace lumine::resources
    ```

- [ ] **Implement Load<T>() with double-checked locking**
  - **Implementation:**
    ```cpp
    template<typename T>
    ResourceHandle<T> ResourceCache::Load(const vfs::Path& path) {
        auto key = path.Hash();

        // Fast path: check if cached (read lock)
        {
            std::shared_lock lock(m_Mutex);
            if (auto it = m_Cache.find(key); it != m_Cache.end()) {
                it->second.lastAccess = std::chrono::steady_clock::now();
                m_Stats.hits++;
                return ResourceHandle<T>(
                    std::static_pointer_cast<T>(it->second.data),
                    path
                );
            }
        }

        // Slow path: load resource (write lock)
        std::unique_lock lock(m_Mutex);

        // Double-check (another thread might have loaded)
        if (auto it = m_Cache.find(key); it != m_Cache.end()) {
            m_Stats.hits++;
            return ResourceHandle<T>(
                std::static_pointer_cast<T>(it->second.data),
                path
            );
        }

        // Actually load
        m_Stats.misses++;
        auto resource = LoadResourceImpl<T>(path);

        CacheEntry entry;
        entry.data = resource;
        entry.lastAccess = std::chrono::steady_clock::now();
        entry.sizeBytes = sizeof(T); // TODO: Get actual size from resource

        m_Cache[key] = entry;
        m_Stats.totalBytes += entry.sizeBytes;
        m_Stats.resourceCount++;

        return ResourceHandle<T>(resource, path);
    }
    ```

- [ ] **Implement LRU eviction**
  - **EvictLRU() implementation:**
    ```cpp
    void ResourceCache::EvictLRU(size_t bytesNeeded) {
        std::unique_lock lock(m_Mutex);

        // Sort by last access time
        std::vector<std::pair<uint64_t, std::chrono::steady_clock::time_point>> entries;
        for (const auto& [key, entry] : m_Cache) {
            entries.emplace_back(key, entry.lastAccess);
        }

        std::sort(entries.begin(), entries.end(),
            [](const auto& a, const auto& b) { return a.second < b.second; });

        size_t freedBytes = 0;
        for (const auto& [key, _] : entries) {
            if (freedBytes >= bytesNeeded) break;

            auto& entry = m_Cache[key];
            freedBytes += entry.sizeBytes;
            m_Stats.totalBytes -= entry.sizeBytes;
            m_Stats.resourceCount--;
            m_Cache.erase(key);
        }
    }
    ```

- [ ] **Implement hot-reload support**
  - **MarkDirty():** Set `dirty` flag on cache entry
  - **On next Load():** Check dirty flag, reload if true

#### Testing Checklist

- [ ] Load same resource 100 times (should cache)
- [ ] Verify cache hit/miss statistics
- [ ] Test eviction under memory pressure
- [ ] Verify thread-safety with 8+ concurrent loads
- [ ] Test MarkDirty() triggers reload

#### Files Created

- `Engine/Tools/src/Resources/ResourceHandle.h`
- `Engine/Tools/src/Resources/ResourceCache.h`
- `Engine/Tools/src/Resources/ResourceCache.cpp`

---

### 3.2 Create Resource Loaders

**Priority:** MEDIUM
**Estimated Time:** 1 week

#### Tasks

- [ ] **Define IResourceLoader interface**
  - **File:** `Engine/Tools/src/Resources/IResourceLoader.h`
  - **Contents:**
    ```cpp
    #pragma once

    #include "Types.h"
    #include "Filesystem/Path.h"
    #include <memory>
    #include <string_view>

    namespace lumine::resources {

    template<typename T>
    class IResourceLoader {
    public:
        virtual ~IResourceLoader() = default;

        virtual std::shared_ptr<T> Load(const vfs::Path& path) = 0;
        virtual bool SupportsExtension(std::string_view ext) const = 0;
        virtual std::string_view GetTypeName() const = 0;
    };

    } // namespace lumine::resources
    ```

- [ ] **Implement ImageLoader**
  - **Files:**
    - `Engine/Tools/src/Resources/Loaders/ImageLoader.h`
    - `Engine/Tools/src/Resources/Loaders/ImageLoader.cpp`

  - **Use stb_image for loading:**
    ```cpp
    #include "stb_image.h"

    struct ImageData {
        u8* pixels = nullptr;
        u32 width = 0;
        u32 height = 0;
        u32 channels = 0;

        ~ImageData() {
            if (pixels) stbi_image_free(pixels);
        }
    };

    class ImageLoader : public IResourceLoader<ImageData> {
    public:
        std::shared_ptr<ImageData> Load(const vfs::Path& path) override;
        bool SupportsExtension(std::string_view ext) const override;
        std::string_view GetTypeName() const override { return "Image"; }
    };
    ```

  - **Load() implementation:**
    ```cpp
    std::shared_ptr<ImageData> ImageLoader::Load(const vfs::Path& path) {
        // Open file via VFS
        auto fileResult = vfs.OpenRead(path);
        if (!fileResult) return nullptr;

        auto& file = fileResult.value();
        auto data = file->ReadAll();

        // Decode with stb_image
        auto image = std::make_shared<ImageData>();
        int w, h, c;
        image->pixels = stbi_load_from_memory(
            data.data(), data.size(),
            &w, &h, &c,
            STBI_rgb_alpha
        );

        image->width = w;
        image->height = h;
        image->channels = 4; // Force RGBA

        return image;
    }
    ```

- [ ] **Implement TextLoader**
  - **Files:**
    - `Engine/Tools/src/Resources/Loaders/TextLoader.h`
    - `Engine/Tools/src/Resources/Loaders/TextLoader.cpp`

  - **Simple text file loading:**
    ```cpp
    struct TextData {
        std::string content;
    };

    class TextLoader : public IResourceLoader<TextData> {
    public:
        std::shared_ptr<TextData> Load(const vfs::Path& path) override {
            auto fileResult = vfs.OpenRead(path);
            if (!fileResult) return nullptr;

            auto text = std::make_shared<TextData>();
            text->content = fileResult.value()->ReadString();
            return text;
        }

        bool SupportsExtension(std::string_view ext) const override {
            return ext == ".txt" || ext == ".json" || ext == ".xml";
        }
    };
    ```

- [ ] **Create LoaderRegistry**
  - **Files:**
    - `Engine/Tools/src/Resources/LoaderRegistry.h`
    - `Engine/Tools/src/Resources/LoaderRegistry.cpp`

  - **Purpose:** Route files to appropriate loader
  - **Implementation:**
    ```cpp
    class LoaderRegistry {
    public:
        template<typename T>
        void Register(std::unique_ptr<IResourceLoader<T>> loader);

        template<typename T>
        IResourceLoader<T>* FindLoader(std::string_view extension) const;

    private:
        std::unordered_map<std::string, std::unique_ptr<IResourceLoader<void>>> m_Loaders;
    };
    ```

- [ ] **Integrate with ResourceCache**
  - **Update LoadResourceImpl<T>():**
    ```cpp
    template<typename T>
    std::shared_ptr<T> ResourceCache::LoadResourceImpl(const vfs::Path& path) {
        auto ext = path.GetExtension();
        auto* loader = m_LoaderRegistry.FindLoader<T>(ext);

        if (!loader) {
            // Log error: no loader for extension
            return nullptr;
        }

        return loader->Load(path);
    }
    ```

#### Testing Checklist

- [ ] Load PNG/JPG textures successfully
- [ ] Load text files (JSON, XML)
- [ ] Verify loader registry finds correct loader
- [ ] Test unsupported file types (should return error)
- [ ] Measure load times for various formats

#### Files Created

- `Engine/Tools/src/Resources/IResourceLoader.h`
- `Engine/Tools/src/Resources/Loaders/ImageLoader.h`
- `Engine/Tools/src/Resources/Loaders/ImageLoader.cpp`
- `Engine/Tools/src/Resources/Loaders/TextLoader.h`
- `Engine/Tools/src/Resources/Loaders/TextLoader.cpp`
- `Engine/Tools/src/Resources/LoaderRegistry.h`
- `Engine/Tools/src/Resources/LoaderRegistry.cpp`

#### Files Modified

- `Engine/Tools/src/Resources/ResourceCache.cpp` (integrate LoaderRegistry)

---

## Phase 4: Archive System (Week 7-8)

### 4.1 Design Archive Format (.lpak)

**Priority:** HIGH
**Estimated Time:** 2-3 days

#### Tasks

- [ ] **Create archive format specification**
  - **File:** `docs/ArchiveFormat.md`
  - **Contents:**
    ```markdown
    # Lumine Archive Format (.lpak)

    ## Overview
    Binary package format for shipping game assets.

    ## File Structure

    ```
    +-------------------+
    | Header (64 bytes) |
    +-------------------+
    | File Data         |
    | (compressed)      |
    +-------------------+
    | Table of Contents |
    | (TOC)             |
    +-------------------+
    ```

    ## Header Layout

    | Offset | Size | Type   | Description                |
    |--------|------|--------|----------------------------|
    | 0x00   | 4    | u32    | Magic ('LPAK')             |
    | 0x04   | 4    | u32    | Version (1)                |
    | 0x08   | 8    | u64    | File count                 |
    | 0x10   | 8    | u64    | TOC offset                 |
    | 0x18   | 1    | u8     | Compression type           |
    | 0x19   | 39   | -      | Reserved                   |

    ## Compression Types

    - 0x00: None
    - 0x01: LZ4
    - 0x02: Zstandard

    ## TOC Entry Layout (32 bytes each)

    | Offset | Size | Type   | Description                |
    |--------|------|--------|----------------------------|
    | 0x00   | 8    | u64    | Path hash                  |
    | 0x08   | 8    | u64    | Data offset                |
    | 0x10   | 8    | u64    | Compressed size            |
    | 0x18   | 8    | u64    | Uncompressed size          |

    ## Path Storage

    - After TOC entries: null-terminated strings
    - TOC entries reference strings by offset
    ```

- [ ] **Define ArchiveTypes.h**
  - **File:** `Engine/Tools/src/Filesystem/ArchiveTypes.h`
  - **Contents:**
    ```cpp
    #pragma once

    #include "Types.h"

    namespace lumine::vfs {

    constexpr u32 ARCHIVE_MAGIC = 0x4B50414C; // 'LPAK'
    constexpr u32 ARCHIVE_VERSION = 1;

    enum class CompressionType : u8 {
        None = 0,
        LZ4 = 1,
        Zstandard = 2
    };

    struct ArchiveHeader {
        u32 magic = ARCHIVE_MAGIC;
        u32 version = ARCHIVE_VERSION;
        u64 fileCount = 0;
        u64 tocOffset = 0;
        CompressionType compression = CompressionType::None;
        u8 reserved[39] = {};
    };
    static_assert(sizeof(ArchiveHeader) == 64);

    struct ArchiveEntry {
        u64 pathHash;
        u64 dataOffset;
        u64 compressedSize;
        u64 uncompressedSize;
    };
    static_assert(sizeof(ArchiveEntry) == 32);

    } // namespace lumine::vfs
    ```

- [ ] **Choose compression library**
  - **Recommendation:** Start with LZ4, add Zstandard later
  - **LZ4 advantages:**
    - Extremely fast decompression (>1 GB/s)
    - Small code footprint
    - MIT licensed
  - **Add as git submodule:**
    ```bash
    git submodule add https://github.com/lz4/lz4.git Engine/Tools/3rdparty/lz4
    ```

- [ ] **Run compression benchmarks**
  - **Test assets:**
    - 512x512 DDS texture (~1MB)
    - Simple mesh (10k vertices, ~500KB)
    - Shader bytecode (~50KB)
  - **Metrics to measure:**
    - Compression ratio
    - Decompression time (target: <1ms per file)
    - Memory usage during decompression

#### Files Created

- `docs/ArchiveFormat.md`
- `Engine/Tools/src/Filesystem/ArchiveTypes.h`

#### Dependencies Added

- LZ4 library (git submodule or CMake FetchContent)

---

### 4.2 Implement Archive Reader

**Priority:** HIGH
**Estimated Time:** 4-5 days

#### Tasks

- [ ] **Complete ArchiveFile implementation**
  - **File:** `Engine/Tools/src/Filesystem/FileImpl/ArchiveFile.cpp`

  - **Constructor:**
    ```cpp
    ArchiveFile::ArchiveFile(const Path& archivePath) {
        // Memory-map the archive
        m_Archive = std::make_unique<MemoryMappedFile>(archivePath, AccessMode::Read);

        if (!m_Archive->IsValid()) {
            // Handle error
            return;
        }

        // Read header
        ArchiveHeader header;
        m_Archive->Read(header);

        if (header.magic != ARCHIVE_MAGIC) {
            // Invalid archive
            return;
        }

        // Parse TOC
        ParseTOC(header);
    }
    ```

  - **ParseTOC():**
    ```cpp
    void ArchiveFile::ParseTOC(const ArchiveHeader& header) {
        m_Archive->Seek(header.tocOffset);

        for (u64 i = 0; i < header.fileCount; ++i) {
            ArchiveEntry entry;
            m_Archive->Read(entry);
            m_Toc[entry.pathHash] = entry;
        }
    }
    ```

  - **OpenFile():**
    ```cpp
    FileResult<std::unique_ptr<IFile>> ArchiveFile::OpenFile(std::string_view relativePath) {
        u64 hash = ComputeHash(relativePath);

        auto it = m_Toc.find(hash);
        if (it == m_Toc.end()) {
            return FileUnexpected{FileErrorStatus{
                .context = "File not in archive",
                .code = FileErrorCode::NotFound
            }};
        }

        return std::make_unique<VirtualArchiveFile>(*m_Archive, it->second);
    }
    ```

  - **Decompress():**
    ```cpp
    std::vector<u8> ArchiveFile::Decompress(std::span<const u8> compressed, CompressionType type) {
        switch (type) {
            case CompressionType::None:
                return std::vector<u8>(compressed.begin(), compressed.end());

            case CompressionType::LZ4: {
                std::vector<u8> decompressed(entry.uncompressedSize);
                LZ4_decompress_safe(
                    reinterpret_cast<const char*>(compressed.data()),
                    reinterpret_cast<char*>(decompressed.data()),
                    compressed.size(),
                    decompressed.size()
                );
                return decompressed;
            }

            default:
                return {};
        }
    }
    ```

- [ ] **Create VirtualArchiveFile class**
  - **Files:**
    - `Engine/Tools/src/Filesystem/FileImpl/VirtualArchiveFile.h`
    - `Engine/Tools/src/Filesystem/FileImpl/VirtualArchiveFile.cpp`

  - **Purpose:** Implements IFile for a file within an archive
  - **Header:**
    ```cpp
    class VirtualArchiveFile : public IFile {
    public:
        VirtualArchiveFile(MemoryMappedFile& archive, const ArchiveEntry& entry);

        size_t Read(void* buffer, size_t size) override;
        size_t Write(const void* buffer, size_t size) override { return 0; } // Read-only
        bool Seek(size_t position) override;
        size_t Tell() const override { return m_Position; }
        size_t Size() const override { return m_DecompressedData.size(); }

        bool IsValid() const noexcept override { return !m_DecompressedData.empty(); }
        bool IsReadable() const noexcept override { return true; }
        bool IsWritable() const noexcept override { return false; }

    private:
        std::vector<u8> m_DecompressedData;  // Decompressed on construction
        size_t m_Position = 0;
    };
    ```

  - **Constructor:**
    ```cpp
    VirtualArchiveFile::VirtualArchiveFile(MemoryMappedFile& archive, const ArchiveEntry& entry) {
        // Read compressed data
        auto compressedView = archive.View(entry.dataOffset, entry.compressedSize);

        // Decompress (handled by ArchiveFile::Decompress)
        m_DecompressedData = Decompress(compressedView, entry.compressionType);
    }
    ```

- [ ] **Integrate with VirtualFileSystem**
  - **Update Mount():**
    ```cpp
    void VirtualFileSystem::Mount(PathDomain domain, std::filesystem::path physicalPath) {
        std::unique_lock lock(m_Mutex);

        MountPoint mp;
        mp.physicalPath = std::filesystem::canonical(physicalPath);

        // Detect archive files
        if (physicalPath.extension() == ".lpak") {
            mp.pFile = std::make_unique<ArchiveFile>(Path(physicalPath));
        } else {
            mp.pFile = nullptr; // Physical directory
        }

        m_MountPoints[domain].insert(m_MountPoints[domain].begin(), std::move(mp));
    }
    ```

  - **Update OpenRead():**
    ```cpp
    FileResult<std::unique_ptr<IFile>> VirtualFileSystem::OpenRead(const Path& path) const {
        auto resolveResult = Resolve(path.GetDomain(), path.GetRelative());
        if (!resolveResult) return FileUnexpected{resolveResult.error()};

        // Check if path is in archive
        for (const auto& mp : m_MountPoints[path.GetDomain()]) {
            if (mp.pFile) { // Is archive
                auto* archive = dynamic_cast<ArchiveFile*>(mp.pFile.get());
                auto fileResult = archive->OpenFile(path.GetRelative());
                if (fileResult) return fileResult;
            } else { // Is physical
                return std::make_unique<PhysicalFile>(resolveResult.value(), AccessMode::Read);
            }
        }

        return FileUnexpected{/* NotFound */};
    }
    ```

#### Testing Checklist

- [ ] Create test .lpak with 10 files (text, images)
- [ ] Mount archive and read files
- [ ] Verify decompression correctness (compare checksums)
- [ ] Test mixed mounting (archive + physical directory)
- [ ] Measure read performance (archive vs physical)

#### Files Created

- `Engine/Tools/src/Filesystem/FileImpl/VirtualArchiveFile.h`
- `Engine/Tools/src/Filesystem/FileImpl/VirtualArchiveFile.cpp`

#### Files Modified

- `Engine/Tools/src/Filesystem/FileImpl/ArchiveFile.h` (add methods)
- `Engine/Tools/src/Filesystem/FileImpl/ArchiveFile.cpp` (complete implementation)
- `Engine/Tools/src/Filesystem/VirtualFileSystem.cpp` (archive support in Mount/OpenRead)

---

### 4.3 Create Archive Builder Tool

**Priority:** MEDIUM
**Estimated Time:** 3-4 days

#### Tasks

- [ ] **Create ArchivePacker project structure**
  - **Directory:** `Tools/ArchivePacker/`
  - **Files:**
    - `main.cpp`
    - `CMakeLists.txt`

- [ ] **Implement command-line interface**
  - **Usage:**
    ```bash
    ArchivePacker.exe -i Assets/ -o game_assets.lpak -c lz4 -v
    ```

  - **Arguments:**
    - `-i, --input <dir>`: Input directory
    - `-o, --output <file>`: Output .lpak file
    - `-c, --compression <type>`: none, lz4, zstd
    - `-v, --verbose`: Print progress
    - `--exclude <pattern>`: Exclude file patterns (*.psd, *.blend)

- [ ] **Implement packing logic**
  - **main.cpp structure:**
    ```cpp
    int main(int argc, char** argv) {
        // Parse arguments
        auto args = ParseArgs(argc, argv);

        // Scan directory
        auto files = ScanDirectory(args.inputDir, args.excludePatterns);

        // Create archive
        ArchivePacker packer(args.outputFile);

        for (const auto& file : files) {
            packer.AddFile(file, args.compression);

            if (args.verbose) {
                std::cout << "Packed: " << file << "\n";
            }
        }

        packer.Finalize();

        std::cout << "Archive created: " << args.outputFile << "\n";
        std::cout << "Files: " << files.size() << "\n";
        std::cout << "Size: " << FormatBytes(packer.GetTotalSize()) << "\n";

        return 0;
    }
    ```

  - **ArchivePacker class:**
    ```cpp
    class ArchivePacker {
    public:
        explicit ArchivePacker(const std::filesystem::path& outputPath);

        void AddFile(const std::filesystem::path& filePath, CompressionType compression);
        void Finalize();

        size_t GetTotalSize() const;

    private:
        void WriteHeader();
        void WriteTOC();

        std::ofstream m_Output;
        std::vector<ArchiveEntry> m_Entries;
        std::vector<std::string> m_Paths;
        size_t m_CurrentOffset = sizeof(ArchiveHeader);
    };
    ```

- [ ] **Add file filtering**
  - **Exclude patterns:**
    - `*.psd`, `*.blend`, `*.max` (source art files)
    - `*.bak`, `*~` (backup files)
    - `.git`, `.svn` (version control)

  - **Implementation:**
    ```cpp
    bool ShouldExclude(const std::filesystem::path& path, const std::vector<std::string>& patterns) {
        for (const auto& pattern : patterns) {
            if (std::regex_match(path.filename().string(), std::regex(pattern))) {
                return true;
            }
        }
        return false;
    }
    ```

- [ ] **Add compression selection per file type**
  - **Strategy:**
    - Text/JSON/XML: High compression (Zstandard)
    - Already compressed (PNG, JPG, OGG): No compression
    - Binary data: Fast compression (LZ4)

  - **Auto-detect:**
    ```cpp
    CompressionType SelectCompression(const std::filesystem::path& path) {
        auto ext = path.extension().string();

        if (ext == ".png" || ext == ".jpg" || ext == ".ogg") {
            return CompressionType::None;
        } else if (ext == ".txt" || ext == ".json" || ext == ".xml") {
            return CompressionType::Zstandard;
        } else {
            return CompressionType::LZ4;
        }
    }
    ```

- [ ] **Integrate with CMake**
  - **CMakeLists.txt:**
    ```cmake
    add_executable(ArchivePacker
        main.cpp
    )

    target_link_libraries(ArchivePacker
        PRIVATE
            LumineTools  # For filesystem types
            lz4
    )

    # Custom target for packing assets
    add_custom_target(PackAssets
        COMMAND ArchivePacker -i ${CMAKE_SOURCE_DIR}/Assets -o ${CMAKE_BINARY_DIR}/game_assets.lpak -c lz4
        DEPENDS ArchivePacker
        COMMENT "Packing game assets..."
    )
    ```

#### Testing Checklist

- [ ] Pack directory with 100+ files
- [ ] Verify all files in archive (use archive reader)
- [ ] Test exclude patterns work correctly
- [ ] Measure compression ratios for different file types
- [ ] Test on large directory (1GB+ assets)

#### Files Created

- `Tools/ArchivePacker/main.cpp`
- `Tools/ArchivePacker/CMakeLists.txt`

#### Files Modified

- Root `CMakeLists.txt` (add subdirectory)

---

## Phase 5: Hot-Reloading & File Watching (Week 9)

### 5.1 Implement FileWatcher

**Priority:** LOW (Development convenience, not shipping feature)
**Estimated Time:** 3-4 days

#### Tasks

- [ ] **Complete FileWatcher implementation**
  - **File:** `Engine/Tools/src/Filesystem/FileWatcher.cpp`

  - **Header definition (existing):**
    ```cpp
    enum class FileEvent {
        Created,
        Modified,
        Deleted
    };

    class FileWatcher {
    public:
        using WatchCallback = std::function<void(const Path&, FileEvent)>;

        FileWatcher();
        ~FileWatcher();

        void Watch(PathDomain domain, WatchCallback callback);
        void Unwatch(PathDomain domain);

    private:
        void WatchThread();

    #ifdef LUMINE_WIN64
        HANDLE m_DirectoryHandle = INVALID_HANDLE_VALUE;
    #else
        int m_InotifyFd = -1;
    #endif
        std::thread m_WatchThread;
        std::atomic<bool> m_Running{false};
        std::unordered_map<PathDomain, WatchCallback> m_Callbacks;
    };
    ```

- [ ] **Implement Windows version**
  - **Use ReadDirectoryChangesW:**
    ```cpp
    void FileWatcher::WatchThread() {
        DWORD bytesReturned;
        char buffer[4096];

        while (m_Running) {
            BOOL result = ReadDirectoryChangesW(
                m_DirectoryHandle,
                buffer,
                sizeof(buffer),
                TRUE, // Watch subdirectories
                FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_CREATION | FILE_NOTIFY_CHANGE_FILE_NAME,
                &bytesReturned,
                nullptr,
                nullptr
            );

            if (!result) continue;

            // Parse FILE_NOTIFY_INFORMATION
            auto* info = reinterpret_cast<FILE_NOTIFY_INFORMATION*>(buffer);

            while (true) {
                std::wstring filename(info->FileName, info->FileNameLength / sizeof(wchar_t));

                FileEvent event;
                switch (info->Action) {
                    case FILE_ACTION_MODIFIED: event = FileEvent::Modified; break;
                    case FILE_ACTION_ADDED: event = FileEvent::Created; break;
                    case FILE_ACTION_REMOVED: event = FileEvent::Deleted; break;
                    default: continue;
                }

                // Trigger callback
                for (auto& [domain, callback] : m_Callbacks) {
                    Path path(domain, ConvertWString(filename));
                    callback(path, event);
                }

                if (info->NextEntryOffset == 0) break;
                info = reinterpret_cast<FILE_NOTIFY_INFORMATION*>(
                    reinterpret_cast<char*>(info) + info->NextEntryOffset
                );
            }
        }
    }
    ```

- [ ] **Implement Linux version (optional)**
  - **Use inotify:**
    ```cpp
    void FileWatcher::WatchThread() {
        char buffer[4096];

        while (m_Running) {
            ssize_t length = read(m_InotifyFd, buffer, sizeof(buffer));
            if (length < 0) continue;

            for (char* ptr = buffer; ptr < buffer + length; ) {
                auto* event = reinterpret_cast<inotify_event*>(ptr);

                FileEvent fileEvent;
                if (event->mask & IN_MODIFY) fileEvent = FileEvent::Modified;
                else if (event->mask & IN_CREATE) fileEvent = FileEvent::Created;
                else if (event->mask & IN_DELETE) fileEvent = FileEvent::Deleted;

                // Trigger callback
                for (auto& [domain, callback] : m_Callbacks) {
                    Path path(domain, event->name);
                    callback(path, fileEvent);
                }

                ptr += sizeof(inotify_event) + event->len;
            }
        }
    }
    ```

- [ ] **Add debouncing**
  - **Problem:** Editors often trigger multiple events per save
  - **Solution:** Buffer events and process after delay
    ```cpp
    class FileWatcher {
    private:
        std::unordered_map<Path, std::chrono::steady_clock::time_point> m_PendingEvents;
        std::mutex m_EventMutex;

        void DebounceEvent(const Path& path, FileEvent event) {
            std::lock_guard lock(m_EventMutex);
            m_PendingEvents[path] = std::chrono::steady_clock::now();
        }

        void ProcessPendingEvents() {
            auto now = std::chrono::steady_clock::now();
            std::lock_guard lock(m_EventMutex);

            for (auto it = m_PendingEvents.begin(); it != m_PendingEvents.end(); ) {
                if (now - it->second > std::chrono::milliseconds(100)) {
                    // Trigger callback
                    it = m_PendingEvents.erase(it);
                } else {
                    ++it;
                }
            }
        }
    };
    ```

- [ ] **Integrate with ResourceCache**
  - **Example usage:**
    ```cpp
    FileWatcher watcher;

    watcher.Watch(PathDomain::Shaders, [&](const Path& path, FileEvent event) {
        if (event == FileEvent::Modified) {
            resourceCache.MarkDirty(path);

            // Auto-reload shader
            if (path.GetExtension() == ".glsl" || path.GetExtension() == ".hlsl") {
                shaderCompiler.RecompileShader(path);
            }
        }
    });
    ```

#### Testing Checklist

- [ ] Edit file, verify callback fires
- [ ] Test rapid successive saves (debouncing)
- [ ] Verify thread-safety (callback from watch thread)
- [ ] Test with shader hot-reload
- [ ] Test with texture hot-reload

#### Files Created

- `Engine/Tools/src/Filesystem/FileWatcher.cpp`

#### Files Modified

- `Engine/Tools/src/Filesystem/FileWatcher.h` (if adding debouncing)

---

## Phase 6: Rendering Integration (Week 10-12)

### 6.1 Create Texture Streaming System

**Priority:** CRITICAL for rendering
**Estimated Time:** 1 week

#### Tasks

- [ ] **Create TextureStreamingConfig**
  - **File:** `Engine/Graphics/src/Resources/TextureStreamingConfig.h`
  - **Contents:**
    ```cpp
    #pragma once

    #include "Types.h"

    namespace lumine::rendering {

    struct TextureStreamingConfig {
        size_t maxResidentBytes = 2ULL * 1024 * 1024 * 1024; // 2GB
        size_t streamChunkSize = 64 * 1024; // 64KB
        u32 mipBias = 0; // Start with lower mips (0 = full quality)
        u32 maxConcurrentUploads = 4;
        bool enableDistanceBasedStreaming = true;
    };

    } // namespace lumine::rendering
    ```

- [ ] **Implement TextureStreamer class**
  - **Files:**
    - `Engine/Graphics/src/Resources/TextureStreamer.h`
    - `Engine/Graphics/src/Resources/TextureStreamer.cpp`

  - **Header:**
    ```cpp
    #pragma once

    #include "TextureStreamingConfig.h"
    #include "Filesystem/VirtualFileSystem.h"
    #include "Filesystem/StreamingManager.h"
    #include "Resources/ResourceCache.h"
    #include <span>

    namespace lumine::rendering {

    struct TextureHandle {
        u64 id = 0;
        bool IsValid() const { return id != 0; }
    };

    enum class TextureFormat {
        RGBA8,
        BC1,  // DXT1
        BC3,  // DXT5
        BC7
    };

    class TextureStreamer {
    public:
        explicit TextureStreamer(
            vfs::VirtualFileSystem& vfs,
            vfs::StreamingManager& streamingMgr,
            const TextureStreamingConfig& config
        );

        // Load texture with progressive mip streaming
        TextureHandle LoadTexture(
            const vfs::Path& path,
            TextureFormat format,
            bool generateMips = true
        );

        // Upload specific mip level (called from streaming callback)
        void UploadMipLevel(TextureHandle handle, u32 mipLevel, std::span<const u8> data);

        // Distance-based streaming priority
        void UpdateStreamingPriority(TextureHandle handle, float cameraDistance);

        // Flush pending GPU uploads (call per frame)
        void FlushUploadQueue(void* cmdBuffer); // CommandBuffer* in actual API

        // Statistics
        size_t GetResidentMemory() const;
        u32 GetLoadedTextureCount() const;

    private:
        struct TextureData {
            TextureHandle handle;
            vfs::Path path;
            TextureFormat format;
            u32 width, height;
            u32 mipLevels;
            u32 currentMipLevel; // Highest loaded mip
            void* gpuResource; // Vulkan VkImage or DX12 ID3D12Resource
        };

        vfs::VirtualFileSystem& m_Vfs;
        vfs::StreamingManager& m_StreamingMgr;
        TextureStreamingConfig m_Config;

        std::unordered_map<u64, TextureData> m_Textures;
        std::mutex m_TextureMutex;

        // Staging buffer for GPU uploads
        struct StagingBuffer {
            void* buffer;
            size_t size;
            size_t offset;
        };
        StagingBuffer m_StagingBuffer;
    };

    } // namespace lumine::rendering
    ```

- [ ] **Implement LoadTexture()**
  - **Progressive loading strategy:**
    ```cpp
    TextureHandle TextureStreamer::LoadTexture(const vfs::Path& path, TextureFormat format, bool generateMips) {
        // 1. Load texture metadata (header) first
        auto metadataFuture = m_StreamingMgr.StreamChunk(path, 0, 128, vfs::StreamPriority::High);

        // 2. Parse header to get dimensions, mip count
        auto metadata = ParseDDSHeader(metadataFuture.get());

        // 3. Create GPU resource (empty, reserve space for all mips)
        auto gpuTexture = CreateGPUTexture(metadata.width, metadata.height, format, metadata.mipLevels);

        // 4. Stream lowest mip first (small, fast to load)
        u32 lowestMip = metadata.mipLevels - 1;
        StreamMipLevel(handle, lowestMip, vfs::StreamPriority::High);

        // 5. Queue higher mips for background loading
        for (u32 mip = lowestMip - 1; mip >= 0; --mip) {
            StreamMipLevel(handle, mip, vfs::StreamPriority::Normal);
        }

        return handle;
    }
    ```

- [ ] **Implement UploadMipLevel()**
  - **GPU upload via staging buffer:**
    ```cpp
    void TextureStreamer::UploadMipLevel(TextureHandle handle, u32 mipLevel, std::span<const u8> data) {
        auto& texture = m_Textures[handle.id];

        // Copy to staging buffer
        memcpy(m_StagingBuffer.buffer + m_StagingBuffer.offset, data.data(), data.size());

        // Queue GPU copy (will be executed in FlushUploadQueue)
        PendingUpload upload;
        upload.texture = texture.gpuResource;
        upload.mipLevel = mipLevel;
        upload.stagingOffset = m_StagingBuffer.offset;
        upload.dataSize = data.size();
        m_PendingUploads.push(upload);

        m_StagingBuffer.offset += data.size();
    }
    ```

- [ ] **Implement FlushUploadQueue()**
  - **Execute GPU copies:**
    ```cpp
    void TextureStreamer::FlushUploadQueue(void* cmdBuffer) {
        while (!m_PendingUploads.empty()) {
            auto upload = m_PendingUploads.front();
            m_PendingUploads.pop();

            // Vulkan: vkCmdCopyBufferToImage
            // DX12: CopyTextureRegion
            RecordTextureCopy(cmdBuffer, upload);
        }

        // Reset staging buffer offset (will be reused next frame)
        m_StagingBuffer.offset = 0;
    }
    ```

- [ ] **Add distance-based priority**
  - **Update priority based on camera distance:**
    ```cpp
    void TextureStreamer::UpdateStreamingPriority(TextureHandle handle, float cameraDistance) {
        vfs::StreamPriority priority;

        if (cameraDistance < 10.0f) {
            priority = vfs::StreamPriority::Critical;
        } else if (cameraDistance < 50.0f) {
            priority = vfs::StreamPriority::High;
        } else {
            priority = vfs::StreamPriority::Normal;
        }

        // Re-queue mip loads with new priority
        // (implementation depends on StreamingManager API)
    }
    ```

#### Testing Checklist

- [ ] Load DDS texture with mipmaps
- [ ] Verify progressive loading (low-res first)
- [ ] Test GPU upload (check texture displays correctly)
- [ ] Measure streaming performance (textures/sec)
- [ ] Test with 100+ textures

#### Files Created

- `Engine/Graphics/src/Resources/TextureStreamingConfig.h`
- `Engine/Graphics/src/Resources/TextureStreamer.h`
- `Engine/Graphics/src/Resources/TextureStreamer.cpp`

---

### 6.2 Create Binary Mesh Format

**Priority:** HIGH
**Estimated Time:** 1 week

#### Tasks

- [ ] **Design .lmesh format**
  - **File:** `docs/MeshFormat.md`
  - **Structure:**
    ```
    +-------------------+
    | Header (64 bytes) |
    +-------------------+
    | Vertex Data       |
    | (interleaved)     |
    +-------------------+
    | Index Data        |
    +-------------------+
    | Bounding Volumes  |
    +-------------------+
    | LOD Metadata      |
    +-------------------+
    ```

  - **Header layout:**
    ```cpp
    struct MeshHeader {
        u32 magic; // 'LMSH'
        u32 version;
        u32 vertexCount;
        u32 indexCount;
        VertexFormat vertexFormat;
        u32 lodLevels;
        AABB boundingBox;
        Sphere boundingSphere;
    };

    enum class VertexFormat : u32 {
        Position3_Normal3_UV2,           // 32 bytes
        Position3_Normal3_Tangent3_UV2,  // 44 bytes
        // Add more as needed
    };
    ```

- [ ] **Create MeshConverter tool**
  - **Location:** `Tools/MeshConverter/`
  - **Usage:**
    ```bash
    MeshConverter.exe model.obj -o model.lmesh --lods 3 --optimize
    ```

  - **Features:**
    - Parse OBJ/FBX with Assimp
    - Interleave vertex data for cache efficiency
    - Generate LOD levels (simplification)
    - Vertex cache optimization (reorder indices)
    - Compression (optional)

  - **Dependencies:**
    - Assimp for input parsing
    - meshoptimizer for vertex cache optimization

  - **main.cpp structure:**
    ```cpp
    int main(int argc, char** argv) {
        auto args = ParseArgs(argc, argv);

        // Load with Assimp
        Assimp::Importer importer;
        const aiScene* scene = importer.ReadFile(args.inputFile, aiProcess_Triangulate);

        // Extract mesh data
        MeshData mesh = ExtractMeshData(scene->mMeshes[0]);

        // Optimize vertex order
        if (args.optimize) {
            mesh = OptimizeVertexCache(mesh);
        }

        // Generate LODs
        if (args.lodLevels > 1) {
            mesh.lods = GenerateLODs(mesh, args.lodLevels);
        }

        // Write .lmesh
        WriteMeshFile(args.outputFile, mesh);

        return 0;
    }
    ```

- [ ] **Implement MeshLoader**
  - **Files:**
    - `Engine/Graphics/src/Resources/MeshLoader.h`
    - `Engine/Graphics/src/Resources/MeshLoader.cpp`

  - **Header:**
    ```cpp
    struct MeshData {
        std::vector<u8> vertexData;
        std::vector<u32> indexData;
        VertexFormat format;
        AABB boundingBox;
        std::vector<LODLevel> lods;
    };

    class MeshLoader : public IResourceLoader<MeshData> {
    public:
        std::shared_ptr<MeshData> Load(const vfs::Path& path) override;
        bool SupportsExtension(std::string_view ext) const override;
    };
    ```

  - **Load() implementation:**
    ```cpp
    std::shared_ptr<MeshData> MeshLoader::Load(const vfs::Path& path) {
        auto fileResult = vfs.OpenRead(path);
        if (!fileResult) return nullptr;

        auto& file = fileResult.value();

        // Read header
        MeshHeader header;
        file->Read(header);

        // Validate magic
        if (header.magic != 'LMSH') return nullptr;

        // Read vertex data
        auto mesh = std::make_shared<MeshData>();
        mesh->vertexData.resize(header.vertexCount * GetVertexSize(header.vertexFormat));
        file->Read(mesh->vertexData.data(), mesh->vertexData.size());

        // Read index data
        mesh->indexData.resize(header.indexCount);
        file->Read(mesh->indexData.data(), header.indexCount * sizeof(u32));

        // Read bounding volumes
        mesh->boundingBox = header.boundingBox;

        return mesh;
    }
    ```

#### Testing Checklist

- [ ] Convert OBJ to .lmesh successfully
- [ ] Load .lmesh and render (compare to original OBJ)
- [ ] Verify vertex cache optimization improves performance
- [ ] Test LOD generation (visual quality at distances)
- [ ] Measure load time (.lmesh vs .obj)

#### Files Created

- `docs/MeshFormat.md`
- `Tools/MeshConverter/main.cpp`
- `Tools/MeshConverter/CMakeLists.txt`
- `Engine/Graphics/src/Resources/MeshLoader.h`
- `Engine/Graphics/src/Resources/MeshLoader.cpp`

#### Dependencies Added

- Assimp (mesh loading)
- meshoptimizer (vertex cache optimization)

---

### 6.3 Implement MeshStreamer (Optional)

**Priority:** LOW
**Skip this unless you have:**
- Open-world game with massive terrain
- Individual meshes >100MB
- Need for spatial chunking

**If needed:**
- Divide mesh into spatial chunks (octree/grid)
- Stream chunks based on camera frustum
- Similar architecture to TextureStreamer

---

## Phase 7: Optimization & Polish (Week 13-14)

### 7.1 Performance Profiling

**Priority:** HIGH
**Estimated Time:** 3-4 days

#### Tasks

- [ ] **Add instrumentation to file I/O**
  - **Timer wrapper:**
    ```cpp
    class ScopedTimer {
    public:
        ScopedTimer(const char* name) : m_Name(name), m_Start(std::chrono::high_resolution_clock::now()) {}
        ~ScopedTimer() {
            auto end = std::chrono::high_resolution_clock::now();
            auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - m_Start).count();
            LOG_PERF("{}: {} μs", m_Name, duration);
        }
    private:
        const char* m_Name;
        std::chrono::high_resolution_clock::time_point m_Start;
    };

    // Usage in VirtualFileSystem::OpenRead()
    ScopedTimer timer("VFS::OpenRead");
    ```

- [ ] **Add cache hit/miss tracking**
  - Already implemented in ResourceCache::Stats
  - Add logging of hit rate per frame
  - Visualize in debug UI

- [ ] **Add streaming bandwidth monitoring**
  - Track bytes loaded per second
  - Identify slow files (>100ms load time)
  - Log warnings for unexpected slow loads

- [ ] **Create performance dashboard**
  - **Real-time overlay (ImGui):**
    - File I/O operations/sec
    - Cache hit rate
    - Streaming memory usage
    - Current texture/mesh count

  - **Log file output:**
    - CSV format for analysis
    - Per-frame metrics
    - Slow file warnings

- [ ] **Run benchmarks**
  - **Test 1: Cache performance**
    - Load 1000 textures (cold cache)
    - Load same 1000 textures (warm cache)
    - Compare load times

  - **Test 2: Streaming throughput**
    - Stream 100MB file in background
    - Measure sustained MB/s
    - Compare to disk specs

  - **Test 3: Multi-threaded loading**
    - Load 100 textures from 8 threads
    - Measure total time
    - Check for lock contention (use profiler)

#### Testing Checklist

- [ ] Profile with large scene (1000+ assets)
- [ ] Identify bottlenecks (lock contention, slow decompress, etc.)
- [ ] Verify streaming saturates disk bandwidth
- [ ] Check cache hit rate >90% in steady state
- [ ] Measure frame time impact of streaming (<1ms)

---

### 7.2 Thread-Safety Hardening

**Priority:** HIGH
**Estimated Time:** 2-3 days

#### Tasks

- [ ] **Audit all shared state**
  - **VirtualFileSystem:**
    - `m_MountPoints` - Protected by `m_Mutex` ✓
    - Check all methods use locks

  - **ResourceCache:**
    - `m_Cache` - Protected by `m_Mutex` ✓
    - Verify double-checked locking is correct

  - **StreamingManager:**
    - `m_RequestQueue` - Protected by `m_QueueMutex` ✓
    - Check atomic operations on counters

- [ ] **Add thread-local file descriptor pools**
  - **Implementation in VirtualFileSystem:**
    ```cpp
    std::unique_ptr<IFile> VirtualFileSystem::OpenThreadLocal(const Path& path) {
        auto threadId = std::this_thread::get_id();

        std::lock_guard lock(m_PoolMutex);
        auto& pool = m_ThreadPools[threadId];

        // Try to reuse from pool
        if (!pool.availableHandles.empty()) {
            auto file = std::move(pool.availableHandles.back());
            pool.availableHandles.pop_back();
            file->Seek(0); // Reset position
            return file;
        }

        // Create new file handle
        return OpenRead(path).value();
    }
    ```

- [ ] **Stress testing**
  - **Test 1: Concurrent mounts**
    - 4 threads mounting different directories simultaneously
    - Verify no crashes/deadlocks

  - **Test 2: High contention reads**
    - 16 threads loading resources concurrently
    - Run for 60 seconds
    - Check for data races with ThreadSanitizer

  - **Test 3: Read/write interleaving**
    - One thread writing cache files
    - Multiple threads reading assets
    - Verify no corruption

- [ ] **Use ThreadSanitizer (TSan)**
  - **CMake configuration:**
    ```cmake
    option(ENABLE_TSAN "Enable ThreadSanitizer" OFF)

    if(ENABLE_TSAN)
        add_compile_options(-fsanitize=thread -g)
        add_link_options(-fsanitize=thread)
    endif()
    ```

  - **Run tests with TSan:**
    ```bash
    cmake -DENABLE_TSAN=ON ..
    make
    ./Tests/FilesystemTests
    ```

#### Testing Checklist

- [ ] No data races detected by TSan
- [ ] No deadlocks under stress testing
- [ ] File descriptor leaks checked (use lsof on Linux)
- [ ] Performance scales with thread count

---

### 7.3 Error Handling & Logging

**Priority:** MEDIUM
**Estimated Time:** 2 days

#### Tasks

- [ ] **Enhance FileErrorStatus**
  - **Add stack trace capture (debug builds):**
    ```cpp
    struct FileErrorStatus {
        std::string context;
        std::error_code systemError;
        FileErrorCode code;

    #ifdef LUMINE_DEBUG
        std::stacktrace trace; // C++23
    #endif
    };
    ```

  - **Add attempted path:**
    ```cpp
    struct FileErrorStatus {
        std::string context;
        std::error_code systemError;
        FileErrorCode code;
        std::string attemptedPath; // NEW
    };
    ```

- [ ] **Integrate with LoggerTools**
  - **Log all file I/O errors:**
    ```cpp
    FileResult<std::unique_ptr<IFile>> VirtualFileSystem::OpenRead(const Path& path) const {
        auto result = OpenReadImpl(path);

        if (!result) {
            LOG_ERROR("Failed to open file: {}", path.ToString());
            LOG_ERROR("  Error: {}", result.error().context);
            LOG_ERROR("  Code: {}", static_cast<int>(result.error().code));
        }

        return result;
    }
    ```

  - **Warn on slow file loads:**
    ```cpp
    auto start = std::chrono::high_resolution_clock::now();
    auto result = LoadFile(path);
    auto duration = std::chrono::high_resolution_clock::now() - start;

    if (duration > std::chrono::milliseconds(100)) {
        LOG_WARN("Slow file load: {} took {} ms", path, duration.count());
    }
    ```

- [ ] **Track failed asset loads**
  - **Add failure counter:**
    ```cpp
    class ResourceCache {
    private:
        std::unordered_map<vfs::Path, u32> m_FailedLoads; // path -> failure count

        void TrackFailedLoad(const vfs::Path& path) {
            m_FailedLoads[path]++;
            if (m_FailedLoads[path] > 3) {
                LOG_ERROR("Repeated load failures for: {}", path);
            }
        }
    };
    ```

- [ ] **Graceful degradation**
  - **Fallback textures:**
    ```cpp
    ResourceHandle<ImageData> TextureStreamer::LoadTexture(const vfs::Path& path) {
        auto result = m_Cache.Load<ImageData>(path);

        if (!result.IsValid()) {
            LOG_WARN("Failed to load texture: {}, using fallback", path);
            return m_FallbackTexture; // Checkerboard pattern
        }

        return result;
    }
    ```

  - **Default meshes:**
    - Missing mesh → Cube placeholder
    - Prevents crashes in release builds

#### Testing Checklist

- [ ] Test loading non-existent file (error logged)
- [ ] Test corrupted archive (graceful error)
- [ ] Verify fallback textures display
- [ ] Check error logs are helpful for debugging

---

## Phase 8: Testing & Documentation (Week 15-16)

### 8.1 Unit Testing

**Priority:** HIGH
**Estimated Time:** 1 week

#### Tasks

- [ ] **Set up test framework**
  - **Add Google Test:**
    ```cmake
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.14.0
    )
    FetchContent_MakeAvailable(googletest)

    enable_testing()
    ```

- [ ] **Create test directory structure**
  ```
  Tests/
  ├── Filesystem/
  │   ├── VFSTests.cpp
  │   ├── PathTests.cpp
  │   ├── ArchiveTests.cpp
  │   └── StreamingTests.cpp
  ├── Resources/
  │   ├── CacheTests.cpp
  │   └── LoaderTests.cpp
  └── CMakeLists.txt
  ```

- [ ] **Write VFS tests**
  - **VFSTests.cpp:**
    ```cpp
    TEST(VirtualFileSystem, MountAndResolve) {
        vfs::VirtualFileSystem vfs;
        vfs.Mount(vfs::PathDomain::Assets, "TestData/Assets");

        auto result = vfs.Resolve(vfs::PathDomain::Assets, "test.txt");
        ASSERT_TRUE(result.has_value());
    }

    TEST(VirtualFileSystem, MountPriority) {
        vfs::VirtualFileSystem vfs;
        vfs.Mount(vfs::PathDomain::Assets, "TestData/Assets1");
        vfs.Mount(vfs::PathDomain::Assets, "TestData/Assets2");

        // Assets2 should take priority (mounted second)
        auto result = vfs.Resolve(vfs::PathDomain::Assets, "shared.txt");
        ASSERT_TRUE(result.has_value());
        // Verify it's from Assets2
    }

    TEST(VirtualFileSystem, ConcurrentReads) {
        vfs::VirtualFileSystem vfs;
        vfs.Mount(vfs::PathDomain::Assets, "TestData/Assets");

        std::vector<std::thread> threads;
        std::atomic<int> successCount{0};

        for (int i = 0; i < 8; ++i) {
            threads.emplace_back([&]() {
                for (int j = 0; j < 100; ++j) {
                    auto result = vfs.OpenRead(vfs::Path(vfs::PathDomain::Assets, "test.txt"));
                    if (result.has_value()) {
                        successCount++;
                    }
                }
            });
        }

        for (auto& t : threads) t.join();
        EXPECT_EQ(successCount, 800);
    }
    ```

- [ ] **Write Path tests**
  - Test hashing consistency
  - Test path normalization
  - Test comparison operators

- [ ] **Write Archive tests**
  - **ArchiveTests.cpp:**
    ```cpp
    TEST(ArchiveFile, ReadFromArchive) {
        // Assumes test.lpak exists in TestData/
        vfs::ArchiveFile archive("TestData/test.lpak");

        auto result = archive.OpenFile("test.txt");
        ASSERT_TRUE(result.has_value());

        auto content = result.value()->ReadString();
        EXPECT_EQ(content, "Hello, World!");
    }

    TEST(ArchiveFile, Decompression) {
        vfs::ArchiveFile archive("TestData/compressed.lpak");

        auto result = archive.OpenFile("large.txt");
        ASSERT_TRUE(result.has_value());

        // Verify decompressed size matches original
        EXPECT_EQ(result.value()->Size(), 1024 * 1024); // 1MB
    }
    ```

- [ ] **Write ResourceCache tests**
  - **CacheTests.cpp:**
    ```cpp
    TEST(ResourceCache, LoadAndCache) {
        resources::ResourceCache cache;

        auto handle1 = cache.Load<ImageData>(vfs::Path("test.png"));
        auto handle2 = cache.Load<ImageData>(vfs::Path("test.png"));

        // Should be same instance (cached)
        EXPECT_EQ(handle1.Get(), handle2.Get());
    }

    TEST(ResourceCache, EvictionUnderPressure) {
        resources::ResourceCache cache;
        cache.SetMemoryBudget(1024); // 1KB budget

        // Load multiple resources exceeding budget
        for (int i = 0; i < 10; ++i) {
            cache.Load<ImageData>(vfs::Path(std::format("test{}.png", i)));
        }

        // Verify cache evicted LRU entries
        auto stats = cache.GetStats();
        EXPECT_LT(stats.totalBytes, 1024);
    }
    ```

- [ ] **Write Streaming tests**
  - Test chunk loading
  - Test cancellation
  - Test priority queue ordering
  - Test memory budget enforcement

#### Testing Checklist

- [ ] All tests pass
- [ ] Test coverage >80% (use lcov/gcov)
- [ ] Thread-safety tests pass (run with TSan)
- [ ] Performance tests meet targets (<1ms file open, etc.)

---

### 8.2 Integration Testing

**Priority:** MEDIUM
**Estimated Time:** 2-3 days

#### Tasks

- [ ] **Create test scenes**
  - **Small scene:**
    - 10 textures (total 10MB)
    - 5 meshes (total 5MB)
    - Expected load time: <1 second

  - **Medium scene:**
    - 100 textures (total 500MB)
    - 50 meshes (total 100MB)
    - Expected load time: <10 seconds

  - **Large scene:**
    - 1000+ textures (total 2GB+)
    - 200+ meshes (total 500MB)
    - Streaming required (won't fit in memory)

- [ ] **Measure load times**
  - **Benchmark tool:**
    ```cpp
    void BenchmarkSceneLoad(const std::string& scenePath) {
        auto start = std::chrono::high_resolution_clock::now();

        Scene scene = LoadScene(scenePath);

        auto end = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();

        std::cout << "Scene: " << scenePath << "\n";
        std::cout << "Load time: " << duration << " ms\n";
        std::cout << "Texture count: " << scene.textures.size() << "\n";
        std::cout << "Mesh count: " << scene.meshes.size() << "\n";
    }
    ```

- [ ] **Measure frame time during streaming**
  - Load large scene
  - Measure frame times while streaming in background
  - Target: <1ms impact on frame time

- [ ] **Measure memory usage**
  - Track memory growth during scene load
  - Verify streaming manager respects budget
  - Check for memory leaks (use Valgrind/Dr. Memory)

#### Testing Checklist

- [ ] Small scene loads in <1 second
- [ ] Medium scene loads in <10 seconds
- [ ] Large scene streams without OOM
- [ ] Frame time remains stable during streaming
- [ ] No memory leaks detected

---

### 8.3 Documentation

**Priority:** MEDIUM
**Estimated Time:** 3-4 days

#### Tasks

- [ ] **Write architecture documentation**
  - **File:** `docs/FilesystemArchitecture.md`
  - **Contents:**
    - System overview diagram
    - Component descriptions
    - Data flow diagrams
    - Thread-safety guarantees
    - Performance characteristics

- [ ] **Document archive format**
  - **File:** `docs/ArchiveFormat.md` (already created in Phase 4)
  - Ensure completeness

- [ ] **Document mesh format**
  - **File:** `docs/MeshFormat.md` (already created in Phase 6)
  - Add examples of reading/writing

- [ ] **Write resource streaming guide**
  - **File:** `docs/ResourceStreaming.md`
  - **Topics:**
    - How streaming works
    - Configuring memory budgets
    - Optimizing for your scene
    - Troubleshooting slow loads

- [ ] **Create code examples**
  - **File:** `docs/FilesystemExamples.md`
  - **Examples:**
    ```cpp
    // Example 1: Basic VFS usage
    vfs::VirtualFileSystem vfs;
    vfs.Mount(vfs::PathDomain::Assets, "Assets/");

    auto fileResult = vfs.OpenRead(vfs::Path(vfs::PathDomain::Assets, "texture.png"));
    if (fileResult) {
        auto data = fileResult.value()->ReadAll();
        // Use data...
    }

    // Example 2: Loading a texture with caching
    resources::ResourceCache cache;
    auto texture = cache.Load<ImageData>(vfs::Path("texture.png"));

    // Example 3: Streaming a large mesh
    vfs::StreamingManager streaming(vfs);
    auto future = streaming.StreamChunk(
        vfs::Path("large_mesh.lmesh"),
        0,
        1024 * 1024, // 1MB chunk
        vfs::StreamPriority::High
    );

    future.then([](std::span<const u8> data) {
        ProcessMeshChunk(data);
    });

    // Example 4: Creating an archive
    ArchivePacker packer("game.lpak");
    packer.AddFile("Assets/texture.png", CompressionType::LZ4);
    packer.Finalize();
    ```

- [ ] **Write API reference**
  - **Use Doxygen comments:**
    ```cpp
    /**
     * @brief Opens a file for reading
     *
     * @param path Virtual path to the file
     * @return FileResult containing IFile pointer or error
     *
     * @note This operation is thread-safe
     * @note File handles must be closed (RAII automatic)
     *
     * Example:
     * @code
     * auto result = vfs.OpenRead(path);
     * if (result) {
     *     auto& file = result.value();
     *     auto data = file->ReadAll();
     * }
     * @endcode
     */
    FileResult<std::unique_ptr<IFile>> OpenRead(const Path& path) const;
    ```

  - **Generate docs:**
    ```bash
    doxygen Doxyfile
    ```

#### Files Created

- `docs/FilesystemArchitecture.md`
- `docs/ResourceStreaming.md`
- `docs/FilesystemExamples.md`

#### Files Modified

- Add Doxygen comments to all public APIs

---

## Critical Path (MVP for Rendering)

If you need rendering functional ASAP, focus on these tasks in order:

### Week 1: Core VFS
1. ✅ Fix FTypes.h syntax (5 minutes)
2. ✅ Implement PhysicalFile (2 days)
3. ✅ Enable VFS thread-safety (1 hour)
4. ✅ Implement VFS core methods (2 days)

**Deliverable:** Can load files from disk via VFS

### Week 2: Resource Caching
1. ✅ Create ResourceHandle (1 day)
2. ✅ Implement ResourceCache (2 days)
3. ✅ Implement ImageLoader (1 day)
4. ✅ Integrate with VFS (1 day)

**Deliverable:** Can load textures with caching

### Week 3: Rendering Integration
1. ✅ Create TextureStreamer basics (3 days)
2. ✅ Integrate with Vulkan/DX12 upload queue (2 days)

**Deliverable:** Textures display in renderer

**Total: 3 weeks for MVP**

After MVP is working, add:
- Streaming (Phase 2)
- Archives (Phase 4)
- Mesh format (Phase 6)

---

## File Creation Reference

### Directory Structure
```
Engine/
├── Graphics/
│   └── src/
│       └── Resources/
│           ├── TextureStreamingConfig.h
│           ├── TextureStreamer.h
│           ├── TextureStreamer.cpp
│           ├── MeshLoader.h
│           └── MeshLoader.cpp
├── Tools/
│   └── src/
│       ├── Filesystem/
│       │   ├── StreamingTypes.h (NEW)
│       │   ├── StreamingManager.h (NEW)
│       │   ├── StreamingManager.cpp (NEW)
│       │   ├── ArchiveTypes.h (NEW)
│       │   ├── FileWatcher.cpp (NEW)
│       │   └── FileImpl/
│       │       ├── PhysicalFile.cpp (NEW)
│       │       ├── MemoryMappedFile.cpp (NEW)
│       │       ├── ArchiveFile.cpp (NEW)
│       │       ├── VirtualArchiveFile.h (NEW)
│       │       └── VirtualArchiveFile.cpp (NEW)
│       └── Resources/ (NEW DIRECTORY)
│           ├── ResourceHandle.h (NEW)
│           ├── ResourceCache.h (NEW)
│           ├── ResourceCache.cpp (NEW)
│           ├── IResourceLoader.h (NEW)
│           ├── LoaderRegistry.h (NEW)
│           ├── LoaderRegistry.cpp (NEW)
│           └── Loaders/ (NEW DIRECTORY)
│               ├── ImageLoader.h (NEW)
│               ├── ImageLoader.cpp (NEW)
│               ├── TextLoader.h (NEW)
│               └── TextLoader.cpp (NEW)
└── Utilities/
    └── src/
        └── Threading/ (NEW DIRECTORY)
            ├── ThreadPool.h (NEW)
            └── ThreadPool.cpp (NEW)

Tools/
├── ArchivePacker/ (NEW DIRECTORY)
│   ├── main.cpp (NEW)
│   └── CMakeLists.txt (NEW)
└── MeshConverter/ (NEW DIRECTORY)
    ├── main.cpp (NEW)
    └── CMakeLists.txt (NEW)

Tests/ (NEW DIRECTORY)
├── Filesystem/
│   ├── VFSTests.cpp (NEW)
│   ├── PathTests.cpp (NEW)
│   ├── ArchiveTests.cpp (NEW)
│   └── StreamingTests.cpp (NEW)
├── Resources/
│   ├── CacheTests.cpp (NEW)
│   └── LoaderTests.cpp (NEW)
└── CMakeLists.txt (NEW)

docs/
├── ArchiveFormat.md (NEW)
├── MeshFormat.md (NEW)
├── FilesystemArchitecture.md (NEW)
├── ResourceStreaming.md (NEW)
└── FilesystemExamples.md (NEW)
```

### Total New Files: ~45

---

## Dependencies to Add

### Required Libraries

1. **LZ4** - Fast compression
   - Repository: https://github.com/lz4/lz4
   - License: BSD
   - Usage: Archive compression
   - Integration: Git submodule or CMake FetchContent

2. **Assimp** - Asset importer
   - Repository: https://github.com/assimp/assimp
   - License: BSD
   - Usage: OBJ/FBX loading in MeshConverter
   - Integration: CMake FetchContent (large library)

3. **Google Test** - Unit testing
   - Repository: https://github.com/google/googletest
   - License: BSD
   - Usage: Unit/integration tests
   - Integration: CMake FetchContent

### Optional Libraries

4. **Zstandard** - High-ratio compression (Phase 4, optional)
   - Repository: https://github.com/facebook/zstd
   - License: BSD/GPLv2 dual
   - Usage: Alternative archive compression

5. **meshoptimizer** - Vertex cache optimization (Phase 6, recommended)
   - Repository: https://github.com/zeux/meshoptimizer
   - License: MIT
   - Usage: Mesh optimization in MeshConverter

### CMake Integration Example

```cmake
# In Engine/Tools/CMakeLists.txt

# LZ4
FetchContent_Declare(
    lz4
    GIT_REPOSITORY https://github.com/lz4/lz4.git
    GIT_TAG v1.9.4
    SOURCE_SUBDIR build/cmake
)
FetchContent_MakeAvailable(lz4)

# Google Test
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.14.0
)
FetchContent_MakeAvailable(googletest)

# Assimp (for MeshConverter only)
FetchContent_Declare(
    assimp
    GIT_REPOSITORY https://github.com/assimp/assimp.git
    GIT_TAG v5.3.1
)
set(ASSIMP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ASSIMP_TOOLS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(assimp)
```

---

## Success Metrics

### Performance Targets

| Metric | Target | Critical? |
|--------|--------|-----------|
| File open latency | <1ms | Yes |
| Texture load (4K, cached) | <0.1ms | Yes |
| Texture load (4K, uncached) | <50ms | Yes |
| Archive decompression | <1ms per file | No |
| Streaming throughput | >500 MB/s | Yes |
| Cache hit rate (steady state) | >90% | Yes |
| Frame time impact (streaming) | <1ms | Yes |
| Memory overhead | <5% of assets | No |

### Functional Requirements

- ✅ Load textures from physical files
- ✅ Load textures from archives
- ✅ Cache resources (no duplicate loads)
- ✅ Stream large files asynchronously
- ✅ Hot-reload shaders/textures (dev mode)
- ✅ Thread-safe concurrent access
- ✅ Binary mesh format (.lmesh)
- ✅ Archive packer tool

---

## Risk Mitigation

### High-Risk Areas

1. **Thread-safety bugs**
   - Mitigation: Extensive testing with ThreadSanitizer
   - Fallback: Add more granular locks if contention is high

2. **Streaming complexity**
   - Mitigation: Start with simple async I/O, add priority queue later
   - Fallback: Synchronous loading acceptable for MVP

3. **Archive format changes**
   - Mitigation: Version field in header, support multiple versions
   - Fallback: Regenerate archives if format breaks

4. **Performance regressions**
   - Mitigation: Benchmark suite run in CI
   - Fallback: Profile and optimize hot paths

### Medium-Risk Areas

1. **Compression library integration**
   - Mitigation: Use well-established libraries (LZ4, Zstd)
   - Fallback: Support uncompressed archives

2. **Mesh format limitations**
   - Mitigation: Design for extensibility (version field, reserved bytes)
   - Fallback: Convert on-the-fly from OBJ

---

## Conclusion

This roadmap provides a structured path from your current VFS skeleton to a production-ready asset management system for multi-threaded Vulkan/DX12 rendering.

**Key Takeaways:**
- **Phase 1-2** (4 weeks): Core VFS + streaming foundation
- **Phase 3** (2 weeks): Resource caching (critical for performance)
- **Phase 4** (2 weeks): Archive system (required for shipping)
- **Phase 5** (1 week): Hot-reloading (dev convenience)
- **Phase 6** (3 weeks): Rendering integration (textures, meshes)
- **Phase 7-8** (4 weeks): Polish, testing, docs

**Critical Path:** Focus on Phases 1, 3, and 6.1 for MVP (5 weeks total).

Good luck with implementation! Refer back to this document for detailed task breakdowns and code examples.
