# Filesystem Design for Rendering Engine

## Overview

This document outlines the design and implementation approach for filesystem handling in a modern C++ rendering engine. The design focuses on flexibility, performance, and cross-platform compatibility using C++17 `<filesystem>` as the foundation.

## Core Design Principles

### 1. Virtual File System (VFS) Abstraction

Rendering engines require more than standard filesystem access:
- Support for archives/packages (ZIP, PAK files)
- Asset streaming from network
- Memory-mapped files for large assets
- Separation of read-only asset directories vs writable user directories
- Hot-reload capability for development

### 2. Path Domain System

Different types of files should be logically separated:

```cpp
enum class PathDomain {
    Assets,      // Read-only: textures, models, shaders
    Shaders,     // May need runtime compilation
    Cache,       // Generated thumbnails, compiled shaders
    UserData,    // Save files, settings
    Temp,        // Temporary files
    Absolute     // Direct filesystem access
};
```

## Architecture

### Virtual File System Class

```cpp
class VirtualFileSystem {
public:
    // Mount points for different domains
    void Mount(PathDomain domain, const std::string& physical_path);
    void MountArchive(PathDomain domain, const std::string& archive_path);

    // Path resolution
    Path Resolve(PathDomain domain, const std::string& relative_path);

    // File operations return smart handles
    std::unique_ptr<IFile> OpenRead(const Path& path);
    std::unique_ptr<IFile> OpenWrite(const Path& path);

    // Async operations for streaming
    Future<FileData> ReadAsync(const Path& path);

    // Queries
    bool Exists(const Path& path);
    std::vector<Path> ListFiles(const Path& directory, const std::string& pattern = "*");

    // File watching for hot-reload
    WatchHandle Watch(const Path& path, std::function<void()> callback);
};
```

### Path Wrapper Class

```cpp
class Path {
private:
    fs::path m_AbsolutePath;
    PathDomain m_Domain;
    std::string m_RelativePath;  // Relative to domain root

public:
    Path() = default;
    Path(PathDomain domain, const std::string& relative);
    explicit Path(const fs::path& absolute);

    // Accessors
    const fs::path& Absolute() const { return m_AbsolutePath; }
    const std::string& Relative() const { return m_RelativePath; }
    PathDomain Domain() const { return m_Domain; }

    // Path manipulation
    Path Parent() const;
    std::string Filename() const;
    std::string Extension() const;
    std::string Stem() const;
    Path WithExtension(const std::string& ext) const;

    // Operators
    Path operator/(const std::string& append) const;
    bool operator==(const Path& other) const;

    // Conversion
    std::string ToString() const;
    const char* c_str() const { return m_AbsolutePath.string().c_str(); }

    // Hashing for asset lookup
    uint64_t Hash() const { return m_Hash; }

private:
    mutable uint64_t m_Hash = 0;
    void ComputeHash() const;
};
```

### File Handle Abstraction

```cpp
// Base interface for different file sources
class IFile {
public:
    virtual ~IFile() = default;

    virtual size_t Read(void* buffer, size_t size) = 0;
    virtual size_t Write(const void* buffer, size_t size) = 0;
    virtual bool Seek(size_t position) = 0;
    virtual size_t Tell() const = 0;
    virtual size_t Size() const = 0;
    virtual bool IsValid() const = 0;

    // Convenience methods
    std::vector<uint8_t> ReadAll();
    std::string ReadString();
    bool WriteString(const std::string& str);
};

// Concrete implementations
class PhysicalFile : public IFile {
    // Standard fstream-based implementation
};

class ArchiveFile : public IFile {
    // Read from ZIP/PAK archives
};

class MemoryFile : public IFile {
    // Read from in-memory buffer
};
```

## Key Features

### 1. Memory Mapping for Large Files

```cpp
class MemoryMappedFile {
public:
    MemoryMappedFile(const Path& path);
    ~MemoryMappedFile();

    const void* Data() const;
    size_t Size() const;

private:
#ifdef _WIN32
    HANDLE m_FileHandle;
    HANDLE m_Mapping;
#else
    int m_FileDescriptor;
#endif
    void* m_Data;
    size_t m_Size;
};
```

**Use Cases:**
- Large texture files
- Mesh data
- Level data
- Streaming assets without loading entire file into memory

### 2. Path Hashing for Fast Asset Lookup

```cpp
// In Path class
uint64_t Hash() const {
    if (m_Hash == 0) {
        ComputeHash();
    }
    return m_Hash;
}

void ComputeHash() const {
    // Use fast hash like xxHash or FNV-1a
    m_Hash = HashString(m_RelativePath);
}

// Usage in asset manager
std::unordered_map<uint64_t, Texture*> m_TextureCache;
auto it = m_TextureCache.find(path.Hash());
```

### 3. Path Normalization

```cpp
std::string NormalizePath(const std::string& path) {
    std::string normalized = path;

    // Convert backslashes to forward slashes
    std::replace(normalized.begin(), normalized.end(), '\\', '/');

    // Remove redundant slashes
    auto new_end = std::unique(normalized.begin(), normalized.end(),
        [](char a, char b) { return a == '/' && b == '/'; });
    normalized.erase(new_end, normalized.end());

    // Optional: lowercase for case-insensitive matching
    // Useful on Windows, may cause issues on Linux
    #ifdef _WIN32
    std::transform(normalized.begin(), normalized.end(),
                   normalized.begin(), ::tolower);
    #endif

    return normalized;
}
```

### 4. Error Handling

Don't throw exceptions in hot paths. Use result types instead:

```cpp
enum class FileError {
    None,
    NotFound,
    AccessDenied,
    AlreadyExists,
    ReadError,
    WriteError,
    Unknown
};

class FileResult {
private:
    FileError m_Error = FileError::None;
    std::unique_ptr<IFile> m_File;

public:
    bool IsValid() const { return m_Error == FileError::None; }
    FileError GetError() const { return m_Error; }
    IFile* Get() { return m_File.get(); }
    IFile* operator->() { return m_File.get(); }
};

// Usage
auto result = vfs.OpenRead(path);
if (result.IsValid()) {
    auto data = result->ReadAll();
} else {
    CORE_ERROR("Failed to open file: {0}", GetErrorString(result.GetError()));
}
```

### 5. Thread Safety

Rendering engines are multi-threaded. The VFS must be thread-safe:

```cpp
class VirtualFileSystem {
private:
    mutable std::shared_mutex m_Mutex;
    std::unordered_map<PathDomain, std::vector<MountPoint>> m_MountPoints;

public:
    Path Resolve(PathDomain domain, const std::string& relative_path) {
        std::shared_lock lock(m_Mutex);  // Multiple readers
        // Resolution logic
    }

    void Mount(PathDomain domain, const std::string& physical_path) {
        std::unique_lock lock(m_Mutex);  // Exclusive writer
        // Mount logic
    }
};
```

### 6. File Watching for Hot-Reload

```cpp
class FileWatcher {
public:
    using Callback = std::function<void(const Path&, FileAction)>;

    WatchHandle Watch(const Path& path, Callback callback);
    void Unwatch(WatchHandle handle);
    void Poll();  // Call once per frame or on worker thread

private:
    // Platform-specific implementation
#ifdef _WIN32
    // Use ReadDirectoryChangesW
#elif defined(__linux__)
    // Use inotify
#elif defined(__APPLE__)
    // Use FSEvents
#endif
};

enum class FileAction {
    Modified,
    Created,
    Deleted,
    Renamed
};
```

## Utility Classes

### FileUtils Helper Functions

```cpp
class FileUtils {
public:
    // Binary operations
    static std::vector<uint8_t> ReadBinary(const Path& path);
    static bool WriteBinary(const Path& path, const void* data, size_t size);

    // Text operations
    static std::string ReadText(const Path& path);
    static bool WriteText(const Path& path, const std::string& text);

    // File queries
    static std::vector<Path> FindFiles(const Path& directory,
                                       const std::string& extension);
    static bool CreateDirectories(const Path& path);
    static uint64_t GetFileHash(const Path& path);  // For asset validation
    static std::time_t GetLastWriteTime(const Path& path);  // For hot-reload
    static uintmax_t GetFileSize(const Path& path);

    // Path utilities
    static Path GetExecutablePath();
    static Path GetUserDataPath();
    static Path GetTempPath();
};
```

## Usage Examples

### Engine Initialization

```cpp
// Initialize VFS with mount points
VFS& vfs = VFS::Instance();

vfs.Mount(PathDomain::Assets, "Assets/");
vfs.Mount(PathDomain::Shaders, "Assets/Shaders/");
vfs.Mount(PathDomain::Cache, FileUtils::GetUserDataPath() / "Cache/");
vfs.Mount(PathDomain::UserData, FileUtils::GetUserDataPath() / "SaveData/");
vfs.Mount(PathDomain::Temp, FileUtils::GetTempPath());

// Mount archived assets (higher priority than loose files)
vfs.MountArchive(PathDomain::Assets, "GameAssets.pak");
```

### Loading Assets

```cpp
// Synchronous loading
Path texturePath(PathDomain::Assets, "Textures/rock_diffuse.png");
if (vfs.Exists(texturePath)) {
    auto file = vfs.OpenRead(texturePath);
    if (file->IsValid()) {
        auto data = file->ReadAll();
        // Load texture from data
    }
}

// Using FileUtils for convenience
auto shaderSource = FileUtils::ReadText(
    Path(PathDomain::Shaders, "pbr.frag")
);
```

### Async Loading for Streaming

```cpp
// Load large asset asynchronously
auto future = vfs.ReadAsync(Path(PathDomain::Assets, "Models/large_mesh.obj"));

future.Then([this](FileData data) {
    // Process on worker thread
    auto mesh = ParseMeshData(data);

    // Upload to GPU on main thread
    EnqueueRenderCommand([mesh]() {
        mesh->UploadToGPU();
    });
});
```

### Hot-Reload Support

```cpp
// Watch shader files for changes
auto shaderPath = Path(PathDomain::Shaders, "pbr.frag");
vfs.Watch(shaderPath, [this, shaderPath]() {
    CORE_INFO("Shader modified: {0}", shaderPath.ToString());
    RecompileShader(shaderPath);
});
```

### Asset Hashing and Caching

```cpp
class TextureManager {
private:
    std::unordered_map<uint64_t, std::shared_ptr<Texture>> m_Cache;

public:
    std::shared_ptr<Texture> Load(const Path& path) {
        uint64_t hash = path.Hash();

        // Check cache first
        auto it = m_Cache.find(hash);
        if (it != m_Cache.end()) {
            return it->second;
        }

        // Load and cache
        auto texture = LoadTextureFromFile(path);
        m_Cache[hash] = texture;
        return texture;
    }
};
```

## Platform-Specific Considerations

### Windows
- Case-insensitive filesystem (usually)
- Supports both `/` and `\` path separators
- MAX_PATH limitation (260 characters) - use `\\?\` prefix for long paths
- Use `ReadDirectoryChangesW` for file watching

### Linux
- Case-sensitive filesystem
- Only `/` path separator
- Use `inotify` for file watching
- Watch out for symlinks

### macOS
- Case-insensitive by default (but case-preserving)
- Only `/` path separator
- Use `FSEvents` for file watching

## Best Practices

### Do's
- Always use `std::error_code` version of `<filesystem>` functions in production code
- Normalize paths to forward slashes internally
- Cache file hashes for frequently accessed assets
- Use memory mapping for large read-only files
- Implement async loading for large assets
- Use path domains instead of hardcoded paths
- Log all file operations for debugging

### Don'ts
- Don't throw exceptions in hot paths
- Don't use relative paths directly - always use path domains
- Don't block the render thread on file I/O
- Don't ignore error codes from filesystem operations
- Don't assume case-sensitivity or insensitivity
- Don't hardcode path separators

## Implementation Checklist

- [ ] Implement `Path` class with domain support
- [ ] Implement `IFile` interface and concrete implementations
- [ ] Implement `VirtualFileSystem` with mount point support
- [ ] Add archive support (ZIP/PAK)
- [ ] Implement `MemoryMappedFile` for large assets
- [ ] Add path hashing for fast lookups
- [ ] Implement `FileWatcher` for hot-reload
- [ ] Create `FileUtils` helper class
- [ ] Add async file loading support
- [ ] Implement thread-safe operations
- [ ] Add comprehensive error handling
- [ ] Write unit tests for all components
- [ ] Add logging integration
- [ ] Profile and optimize hot paths

## References

- [C++ Filesystem Library](https://en.cppreference.com/w/cpp/filesystem)
- [Virtual File Systems in Game Engines](https://en.wikipedia.org/wiki/Virtual_file_system)
- Modern C++ Design Patterns
- Game Engine Architecture (Jason Gregory)
