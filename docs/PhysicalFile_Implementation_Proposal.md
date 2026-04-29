# PhysicalFile Cross-Platform Implementation Proposal

**Document Version:** 1.0
**Date:** January 31, 2026
**Target Platforms:** Windows (Win32 API), Linux (POSIX)
**C++ Standard:** C++23

---

## Table of Contents

1. [Analysis of Current Header](#analysis-of-current-header)
2. [Design Decisions](#design-decisions)
3. [Platform-Specific Considerations](#platform-specific-considerations)
4. [Complete Implementation](#complete-implementation)
5. [Error Handling Strategy](#error-handling-strategy)
6. [Testing Strategy](#testing-strategy)
7. [Performance Characteristics](#performance-characteristics)

---

## Analysis of Current Header

### File Location
`Engine/Tools/src/VirtualFileSystem/File/PhysicalFile.h`

### Current Design

```cpp
class PhysicalFile : public IFile {
    struct Impl;  // Forward declaration (Pimpl idiom)

public:
    explicit PhysicalFile(const Path& path, AccessMode mode);
    ~PhysicalFile() override;

    // Delete copy semantics (RAII file handle)
    PhysicalFile(const PhysicalFile&) = delete;
    PhysicalFile& operator=(const PhysicalFile&) = delete;

    // Move semantics (transfer ownership)
    PhysicalFile(PhysicalFile&& other) noexcept;
    PhysicalFile& operator=(PhysicalFile&& other) noexcept;

    // IFile interface
    size_t Read(void* buffer, size_t size) override;
    size_t Write(const void* buffer, size_t size) override;
    bool Seek(size_t position) override;
    size_t Tell() const override;
    size_t Size() const override;

    [[nodiscard]] bool IsValid() const noexcept override;
    [[nodiscard]] bool IsReadable() const noexcept override;
    [[nodiscard]] bool IsWritable() const noexcept override;

private:
    std::unique_ptr<Impl> m_pImpl;
};
```

### Design Strengths

✅ **Pimpl Idiom** - Hides platform-specific implementation details
✅ **RAII** - File handles managed automatically via constructor/destructor
✅ **Move Semantics** - Efficient transfer of file handles
✅ **No Copy Semantics** - Prevents accidental file handle duplication
✅ **`[[nodiscard]]`** - Forces error checking on state queries

### Dependencies

- `IFile` interface (virtual base class)
- `Path` class (domain-based path abstraction)
- `AccessMode` enum (`Read`, `Write`, `ReadWrite`)
- `ErrorCode` enum for error reporting

---

## Design Decisions

### 1. Platform Detection Strategy

```cpp
// Use standard platform detection macros
#if defined(_WIN32) || defined(_WIN64)
    #define LUMINE_PLATFORM_WINDOWS
#elif defined(__linux__)
    #define LUMINE_PLATFORM_LINUX
#elif defined(__APPLE__)
    #define LUMINE_PLATFORM_MACOS
#else
    #error "Unsupported platform"
#endif
```

**Rationale:** Cross-platform code needs compile-time platform selection.

### 2. File Handle Types

| Platform | Handle Type | Invalid Value | API |
|----------|-------------|---------------|-----|
| Windows | `HANDLE` | `INVALID_HANDLE_VALUE` | Win32 API (`CreateFileW`, `ReadFile`, `WriteFile`) |
| Linux | `int` (file descriptor) | `-1` | POSIX API (`open`, `read`, `write`) |

**Choice:** Use native APIs instead of C `FILE*` for:
- Better performance (no buffering overhead)
- Direct control over caching and synchronization
- Support for memory-mapped files later
- Async I/O support (overlapped I/O on Windows, `io_uring` on Linux)

### 3. Error Handling

**Problem:** Platform APIs return errors differently:
- Windows: `GetLastError()` returns Win32 error code
- Linux: `errno` contains POSIX error code

**Solution:** Convert platform errors to `ErrorCode` enum:

```cpp
ErrorCode GetLastFileError() {
#ifdef LUMINE_PLATFORM_WINDOWS
    DWORD error = GetLastError();
    switch (error) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
            return ErrorCode::FileNotFound;
        case ERROR_ACCESS_DENIED:
            return ErrorCode::AccessDenied;
        case ERROR_INVALID_NAME:
            return ErrorCode::InvalidPath;
        default:
            return ErrorCode::IOError;
    }
#else
    switch (errno) {
        case ENOENT:
            return ErrorCode::FileNotFound;
        case EACCES:
        case EPERM:
            return ErrorCode::AccessDenied;
        case EINVAL:
            return ErrorCode::InvalidPath;
        default:
            return ErrorCode::IOError;
    }
#endif
}
```

### 4. File Size Caching

**Decision:** Cache file size in constructor to avoid repeated system calls.

**Rationale:**
- `Size()` is called frequently (asset loaders check size before allocation)
- File size doesn't change during lifetime (immutable contract)
- Small memory cost (8 bytes) for significant performance gain

**Edge Case:** Files that grow while open (logs, downloads) won't see size updates. This is acceptable for asset loading use case.

### 5. Buffering Strategy

**Decision:** No internal buffering (unbuffered I/O).

**Rationale:**
- Rendering engines often use large reads (MB-sized textures/meshes)
- OS page cache provides sufficient buffering
- Avoids double-buffering overhead
- Predictable memory usage

### 6. Text vs Binary Mode

**Decision:** Always use binary mode.

**Rationale:**
- Asset files (textures, meshes, shaders) are binary data
- Text files can be read as binary and converted by caller
- Avoids Windows CRLF translation bugs
- Consistent behavior across platforms

---

## Platform-Specific Considerations

### Windows Specifics

#### 1. Wide Character Paths

Windows filesystem API requires `wchar_t*` (UTF-16):

```cpp
// Convert std::filesystem::path to wide string
auto wpath = path.GetAbsolute().wstring();
HANDLE handle = CreateFileW(wpath.c_str(), ...);
```

#### 2. Access Mode Mapping

| AccessMode | Desired Access | Creation Disposition |
|------------|----------------|----------------------|
| `Read` | `GENERIC_READ` | `OPEN_EXISTING` |
| `Write` | `GENERIC_WRITE` | `CREATE_ALWAYS` |
| `ReadWrite` | `GENERIC_READ \| GENERIC_WRITE` | `OPEN_ALWAYS` |

#### 3. Share Mode

**Decision:** `FILE_SHARE_READ` for read-only files, `0` (exclusive) for writable files.

**Rationale:**
- Multiple readers allowed (common for textures/shaders)
- Writers need exclusive access (prevent corruption)

#### 4. File Pointer Operations

```cpp
// Seek: Use SetFilePointerEx (supports 64-bit offsets)
LARGE_INTEGER offset;
offset.QuadPart = position;
SetFilePointerEx(handle, offset, nullptr, FILE_BEGIN);

// Tell: Use SetFilePointerEx with 0 offset
LARGE_INTEGER zero = {};
LARGE_INTEGER current;
SetFilePointerEx(handle, zero, &current, FILE_CURRENT);

// Size: Use GetFileSizeEx
LARGE_INTEGER fileSize;
GetFileSizeEx(handle, &fileSize);
size_t size = static_cast<size_t>(fileSize.QuadPart);
```

### Linux Specifics

#### 1. File Descriptor Flags

| AccessMode | Open Flags |
|------------|------------|
| `Read` | `O_RDONLY` |
| `Write` | `O_WRONLY \| O_CREAT \| O_TRUNC` |
| `ReadWrite` | `O_RDWR \| O_CREAT` |

#### 2. File Permissions

**Decision:** Use `0644` (rw-r--r--) for new files.

```cpp
int fd = open(path.c_str(), flags, 0644);
```

#### 3. Large File Support

**Requirement:** Enable 64-bit file offsets on 32-bit systems.

```cpp
// Compile with: -D_FILE_OFFSET_BITS=64
// Ensures off_t is 64-bit even on 32-bit platforms
```

#### 4. File Pointer Operations

```cpp
// Seek: Use lseek
off_t newPos = lseek(fd, position, SEEK_SET);

// Tell: lseek with 0 offset
off_t currentPos = lseek(fd, 0, SEEK_CUR);

// Size: Use fstat
struct stat statBuf;
fstat(fd, &statBuf);
size_t size = statBuf.st_size;
```

---

## Complete Implementation

### PhysicalFile.cpp

```cpp
#include "PhysicalFile.h"
#include "Logging/Logger.h"

#include <cstring>

// Platform detection
#if defined(_WIN32) || defined(_WIN64)
    #define LUMINE_PLATFORM_WINDOWS
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#elif defined(__linux__)
    #define LUMINE_PLATFORM_LINUX
    #include <fcntl.h>
    #include <unistd.h>
    #include <sys/stat.h>
    #include <cerrno>
#else
    #error "Unsupported platform for PhysicalFile"
#endif

namespace lumine::vfs
{

// ============================================================================
// Platform-Specific Implementation (Pimpl)
// ============================================================================

struct PhysicalFile::Impl {
    // Platform-specific file handle
#ifdef LUMINE_PLATFORM_WINDOWS
    HANDLE fileHandle = INVALID_HANDLE_VALUE;
#else
    int fd = -1;
#endif

    // Cached metadata
    size_t fileSize = 0;
    size_t currentPosition = 0;
    AccessMode mode;
    bool isValid = false;

    // Constructor: Open file with platform-specific API
    Impl(const Path& path, AccessMode accessMode)
        : mode(accessMode)
    {
        OpenFile(path);
    }

    // Destructor: Close file handle
    ~Impl() {
        CloseFile();
    }

    // ========================================================================
    // Windows Implementation
    // ========================================================================

#ifdef LUMINE_PLATFORM_WINDOWS

    void OpenFile(const Path& path) {
        // Map AccessMode to Windows flags
        DWORD desiredAccess = 0;
        DWORD shareMode = 0;
        DWORD creationDisposition = 0;

        switch (mode) {
            case AccessMode::Read:
                desiredAccess = GENERIC_READ;
                shareMode = FILE_SHARE_READ;  // Allow multiple readers
                creationDisposition = OPEN_EXISTING;
                break;

            case AccessMode::Write:
                desiredAccess = GENERIC_WRITE;
                shareMode = 0;  // Exclusive access
                creationDisposition = CREATE_ALWAYS;
                break;

            case AccessMode::ReadWrite:
                desiredAccess = GENERIC_READ | GENERIC_WRITE;
                shareMode = 0;  // Exclusive access
                creationDisposition = OPEN_ALWAYS;
                break;
        }

        // Open file (wide character path for Unicode support)
        fileHandle = CreateFileW(
            path.GetAbsolute().wstring().c_str(),
            desiredAccess,
            shareMode,
            nullptr,                    // Security attributes
            creationDisposition,
            FILE_ATTRIBUTE_NORMAL,
            nullptr                     // Template file
        );

        if (fileHandle == INVALID_HANDLE_VALUE) {
            DWORD error = GetLastError();
            LOG_ERROR("Failed to open file: {} (Win32 error: {})",
                path.ToString(), error);
            isValid = false;
            return;
        }

        // Cache file size
        LARGE_INTEGER size;
        if (GetFileSizeEx(fileHandle, &size)) {
            fileSize = static_cast<size_t>(size.QuadPart);
        } else {
            LOG_WARN("Failed to get file size: {}", path.ToString());
            fileSize = 0;
        }

        currentPosition = 0;
        isValid = true;

        LOG_TRACE("Opened file: {} (size: {} bytes, mode: {})",
            path.ToString(), fileSize, static_cast<int>(mode));
    }

    void CloseFile() {
        if (fileHandle != INVALID_HANDLE_VALUE) {
            CloseHandle(fileHandle);
            fileHandle = INVALID_HANDLE_VALUE;
            isValid = false;
        }
    }

    size_t Read(void* buffer, size_t size) {
        if (!isValid || buffer == nullptr || size == 0) {
            return 0;
        }

        DWORD bytesRead = 0;
        BOOL success = ReadFile(
            fileHandle,
            buffer,
            static_cast<DWORD>(size),
            &bytesRead,
            nullptr  // Not using overlapped I/O
        );

        if (!success) {
            DWORD error = GetLastError();
            LOG_ERROR("Read failed (Win32 error: {})", error);
            return 0;
        }

        currentPosition += bytesRead;
        return static_cast<size_t>(bytesRead);
    }

    size_t Write(const void* buffer, size_t size) {
        if (!isValid || buffer == nullptr || size == 0) {
            return 0;
        }

        DWORD bytesWritten = 0;
        BOOL success = WriteFile(
            fileHandle,
            buffer,
            static_cast<DWORD>(size),
            &bytesWritten,
            nullptr  // Not using overlapped I/O
        );

        if (!success) {
            DWORD error = GetLastError();
            LOG_ERROR("Write failed (Win32 error: {})", error);
            return 0;
        }

        currentPosition += bytesWritten;

        // Update cached size if we wrote past EOF
        if (currentPosition > fileSize) {
            fileSize = currentPosition;
        }

        return static_cast<size_t>(bytesWritten);
    }

    bool Seek(size_t position) {
        if (!isValid) {
            return false;
        }

        LARGE_INTEGER offset;
        offset.QuadPart = static_cast<LONGLONG>(position);

        BOOL success = SetFilePointerEx(
            fileHandle,
            offset,
            nullptr,      // Don't need new position (we track it)
            FILE_BEGIN    // Absolute positioning
        );

        if (!success) {
            DWORD error = GetLastError();
            LOG_ERROR("Seek failed (Win32 error: {})", error);
            return false;
        }

        currentPosition = position;
        return true;
    }

    size_t Tell() const {
        return currentPosition;
    }

    size_t Size() const {
        return fileSize;
    }

    bool IsReadable() const {
        return isValid && (mode == AccessMode::Read || mode == AccessMode::ReadWrite);
    }

    bool IsWritable() const {
        return isValid && (mode == AccessMode::Write || mode == AccessMode::ReadWrite);
    }

#else  // Linux Implementation

    // ========================================================================
    // Linux (POSIX) Implementation
    // ========================================================================

    void OpenFile(const Path& path) {
        // Map AccessMode to POSIX flags
        int flags = 0;
        mode_t permissions = 0644;  // rw-r--r--

        switch (mode) {
            case AccessMode::Read:
                flags = O_RDONLY;
                break;

            case AccessMode::Write:
                flags = O_WRONLY | O_CREAT | O_TRUNC;
                break;

            case AccessMode::ReadWrite:
                flags = O_RDWR | O_CREAT;
                break;
        }

        // Open file
        fd = open(path.GetAbsolute().c_str(), flags, permissions);

        if (fd < 0) {
            int error = errno;
            LOG_ERROR("Failed to open file: {} (errno: {})",
                path.ToString(), error);
            isValid = false;
            return;
        }

        // Cache file size
        struct stat statBuf;
        if (fstat(fd, &statBuf) == 0) {
            fileSize = static_cast<size_t>(statBuf.st_size);
        } else {
            LOG_WARN("Failed to get file size: {}", path.ToString());
            fileSize = 0;
        }

        currentPosition = 0;
        isValid = true;

        LOG_TRACE("Opened file: {} (size: {} bytes, mode: {})",
            path.ToString(), fileSize, static_cast<int>(mode));
    }

    void CloseFile() {
        if (fd >= 0) {
            close(fd);
            fd = -1;
            isValid = false;
        }
    }

    size_t Read(void* buffer, size_t size) {
        if (!isValid || buffer == nullptr || size == 0) {
            return 0;
        }

        ssize_t bytesRead = read(fd, buffer, size);

        if (bytesRead < 0) {
            int error = errno;
            LOG_ERROR("Read failed (errno: {})", error);
            return 0;
        }

        currentPosition += bytesRead;
        return static_cast<size_t>(bytesRead);
    }

    size_t Write(const void* buffer, size_t size) {
        if (!isValid || buffer == nullptr || size == 0) {
            return 0;
        }

        ssize_t bytesWritten = write(fd, buffer, size);

        if (bytesWritten < 0) {
            int error = errno;
            LOG_ERROR("Write failed (errno: {})", error);
            return 0;
        }

        currentPosition += bytesWritten;

        // Update cached size if we wrote past EOF
        if (currentPosition > fileSize) {
            fileSize = currentPosition;
        }

        return static_cast<size_t>(bytesWritten);
    }

    bool Seek(size_t position) {
        if (!isValid) {
            return false;
        }

        off_t newPos = lseek(fd, static_cast<off_t>(position), SEEK_SET);

        if (newPos < 0) {
            int error = errno;
            LOG_ERROR("Seek failed (errno: {})", error);
            return false;
        }

        currentPosition = static_cast<size_t>(newPos);
        return true;
    }

    size_t Tell() const {
        return currentPosition;
    }

    size_t Size() const {
        return fileSize;
    }

    bool IsReadable() const {
        return isValid && (mode == AccessMode::Read || mode == AccessMode::ReadWrite);
    }

    bool IsWritable() const {
        return isValid && (mode == AccessMode::Write || mode == AccessMode::ReadWrite);
    }

#endif  // Platform selection
};

// ============================================================================
// PhysicalFile Public Interface
// ============================================================================

PhysicalFile::PhysicalFile(const Path& path, AccessMode mode)
    : m_pImpl(std::make_unique<Impl>(path, mode))
{
}

PhysicalFile::~PhysicalFile() = default;

// Move constructor
PhysicalFile::PhysicalFile(PhysicalFile&& other) noexcept
    : m_pImpl(std::move(other.m_pImpl))
{
}

// Move assignment
PhysicalFile& PhysicalFile::operator=(PhysicalFile&& other) noexcept {
    if (this != &other) {
        m_pImpl = std::move(other.m_pImpl);
    }
    return *this;
}

// Delegate all IFile methods to Impl
size_t PhysicalFile::Read(void* buffer, size_t size) {
    return m_pImpl ? m_pImpl->Read(buffer, size) : 0;
}

size_t PhysicalFile::Write(const void* buffer, size_t size) {
    return m_pImpl ? m_pImpl->Write(buffer, size) : 0;
}

bool PhysicalFile::Seek(size_t position) {
    return m_pImpl ? m_pImpl->Seek(position) : false;
}

size_t PhysicalFile::Tell() const {
    return m_pImpl ? m_pImpl->Tell() : 0;
}

size_t PhysicalFile::Size() const {
    return m_pImpl ? m_pImpl->Size() : 0;
}

bool PhysicalFile::IsValid() const noexcept {
    return m_pImpl && m_pImpl->isValid;
}

bool PhysicalFile::IsReadable() const noexcept {
    return m_pImpl && m_pImpl->IsReadable();
}

bool PhysicalFile::IsWritable() const noexcept {
    return m_pImpl && m_pImpl->IsWritable();
}

}  // namespace lumine::vfs
```

---

## Error Handling Strategy

### 1. Graceful Degradation

**Philosophy:** Never throw exceptions, always return safe defaults.

```cpp
// Bad: Throws exception
size_t Read(void* buffer, size_t size) {
    if (!isValid) {
        throw std::runtime_error("File not open");
    }
    // ...
}

// Good: Returns 0 (no bytes read)
size_t Read(void* buffer, size_t size) {
    if (!isValid || buffer == nullptr || size == 0) {
        return 0;
    }
    // ...
}
```

**Rationale:** Matches Vulkan/DX12 error handling philosophy; errors are expected.

### 2. Logging Integration

```cpp
// Log errors at appropriate levels
LOG_ERROR("Failed to open file: {} (Win32 error: {})", path, error);  // Critical
LOG_WARN("Failed to get file size: {}", path);                        // Recoverable
LOG_TRACE("Opened file: {} (size: {} bytes)", path, size);            // Debug
```

### 3. Caller Validation

```cpp
// Caller checks return values
auto file = PhysicalFile(path, AccessMode::Read);

if (!file.IsValid()) {
    LOG_ERROR("Failed to open texture: {}", path);
    return GetFallbackTexture();
}

size_t bytesRead = file.Read(buffer, size);
if (bytesRead != size) {
    LOG_WARN("Partial read: {} of {} bytes", bytesRead, size);
}
```

### 4. Platform Error Conversion

```cpp
ErrorCode ConvertPlatformError() {
#ifdef LUMINE_PLATFORM_WINDOWS
    DWORD error = GetLastError();
    switch (error) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
            return ErrorCode::FileNotFound;
        case ERROR_ACCESS_DENIED:
            return ErrorCode::AccessDenied;
        case ERROR_INVALID_NAME:
        case ERROR_INVALID_PARAMETER:
            return ErrorCode::InvalidPath;
        case ERROR_DISK_FULL:
        case ERROR_HANDLE_DISK_FULL:
            return ErrorCode::IOError;
        default:
            return ErrorCode::IOError;
    }
#else
    switch (errno) {
        case ENOENT:
            return ErrorCode::FileNotFound;
        case EACCES:
        case EPERM:
            return ErrorCode::AccessDenied;
        case EINVAL:
        case ENAMETOOLONG:
            return ErrorCode::InvalidPath;
        case ENOSPC:
        case EIO:
            return ErrorCode::IOError;
        default:
            return ErrorCode::IOError;
    }
#endif
}
```

---

## Testing Strategy

### Unit Tests (GoogleTest)

```cpp
// PhysicalFileTests.cpp
#include <gtest/gtest.h>
#include "VirtualFileSystem/File/PhysicalFile.h"

using namespace lumine::vfs;

class PhysicalFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Create test directory
        testDir = std::filesystem::temp_directory_path() / "lumine_test";
        std::filesystem::create_directories(testDir);
    }

    void TearDown() override {
        // Cleanup
        std::filesystem::remove_all(testDir);
    }

    std::filesystem::path testDir;
};

// Test 1: Open existing file for reading
TEST_F(PhysicalFileTest, OpenExistingFileRead) {
    // Create test file
    auto testFile = testDir / "test.bin";
    {
        std::ofstream ofs(testFile, std::ios::binary);
        ofs << "Hello, World!";
    }

    // Open with PhysicalFile
    Path path(testFile);
    PhysicalFile file(path, AccessMode::Read);

    ASSERT_TRUE(file.IsValid());
    ASSERT_TRUE(file.IsReadable());
    ASSERT_FALSE(file.IsWritable());
    EXPECT_EQ(file.Size(), 13);
}

// Test 2: Read entire file
TEST_F(PhysicalFileTest, ReadEntireFile) {
    auto testFile = testDir / "data.bin";
    const char* expected = "Test Data";
    {
        std::ofstream ofs(testFile, std::ios::binary);
        ofs << expected;
    }

    Path path(testFile);
    PhysicalFile file(path, AccessMode::Read);

    ASSERT_TRUE(file.IsValid());

    char buffer[32] = {};
    size_t bytesRead = file.Read(buffer, 9);

    EXPECT_EQ(bytesRead, 9);
    EXPECT_STREQ(buffer, expected);
}

// Test 3: Write to new file
TEST_F(PhysicalFileTest, WriteNewFile) {
    auto testFile = testDir / "output.bin";

    Path path(testFile);
    PhysicalFile file(path, AccessMode::Write);

    ASSERT_TRUE(file.IsValid());
    ASSERT_TRUE(file.IsWritable());

    const char* data = "Output Data";
    size_t bytesWritten = file.Write(data, 11);

    EXPECT_EQ(bytesWritten, 11);
    EXPECT_EQ(file.Size(), 11);
}

// Test 4: Seek and Tell
TEST_F(PhysicalFileTest, SeekAndTell) {
    auto testFile = testDir / "seek.bin";
    {
        std::ofstream ofs(testFile, std::ios::binary);
        ofs << "0123456789";
    }

    Path path(testFile);
    PhysicalFile file(path, AccessMode::Read);

    ASSERT_TRUE(file.IsValid());

    // Seek to position 5
    EXPECT_TRUE(file.Seek(5));
    EXPECT_EQ(file.Tell(), 5);

    // Read from position 5
    char buffer[6] = {};
    file.Read(buffer, 5);
    EXPECT_STREQ(buffer, "56789");
    EXPECT_EQ(file.Tell(), 10);
}

// Test 5: Open non-existent file
TEST_F(PhysicalFileTest, OpenNonExistentFile) {
    Path path(testDir / "does_not_exist.bin");
    PhysicalFile file(path, AccessMode::Read);

    EXPECT_FALSE(file.IsValid());
    EXPECT_FALSE(file.IsReadable());
}

// Test 6: Move semantics
TEST_F(PhysicalFileTest, MoveSemantics) {
    auto testFile = testDir / "move.bin";
    {
        std::ofstream ofs(testFile, std::ios::binary);
        ofs << "Move Test";
    }

    Path path(testFile);
    PhysicalFile file1(path, AccessMode::Read);
    ASSERT_TRUE(file1.IsValid());

    // Move constructor
    PhysicalFile file2(std::move(file1));
    EXPECT_TRUE(file2.IsValid());
    EXPECT_EQ(file2.Size(), 9);

    // file1 should be moved-from (implementation-defined state)
    // Don't rely on file1 being invalid, just don't use it
}

// Test 7: Large file (>4GB on 64-bit systems)
TEST_F(PhysicalFileTest, LargeFileSupport) {
    // Skip on 32-bit or if not enough disk space
    if (sizeof(size_t) < 8) {
        GTEST_SKIP() << "64-bit platform required";
    }

    auto testFile = testDir / "large.bin";
    size_t largeSize = 5ULL * 1024 * 1024 * 1024;  // 5GB

    // Create sparse file (doesn't actually use 5GB on disk)
    {
        PhysicalFile file(Path(testFile), AccessMode::Write);
        ASSERT_TRUE(file.IsValid());
        ASSERT_TRUE(file.Seek(largeSize - 1));
        char byte = 0;
        file.Write(&byte, 1);
    }

    // Read from large file
    PhysicalFile file(Path(testFile), AccessMode::Read);
    EXPECT_TRUE(file.IsValid());
    EXPECT_GE(file.Size(), largeSize - 1);
}

// Test 8: ReadWrite mode
TEST_F(PhysicalFileTest, ReadWriteMode) {
    auto testFile = testDir / "readwrite.bin";

    Path path(testFile);
    PhysicalFile file(path, AccessMode::ReadWrite);

    ASSERT_TRUE(file.IsValid());
    ASSERT_TRUE(file.IsReadable());
    ASSERT_TRUE(file.IsWritable());

    // Write
    const char* data = "RW Test";
    EXPECT_EQ(file.Write(data, 7), 7);

    // Seek back to start
    EXPECT_TRUE(file.Seek(0));

    // Read
    char buffer[8] = {};
    EXPECT_EQ(file.Read(buffer, 7), 7);
    EXPECT_STREQ(buffer, data);
}
```

### Platform-Specific Tests

```cpp
#ifdef LUMINE_PLATFORM_WINDOWS
TEST_F(PhysicalFileTest, WindowsLongPath) {
    // Windows MAX_PATH limitation (260 chars)
    // Use \\?\ prefix for long paths
    auto longPath = testDir;
    for (int i = 0; i < 20; ++i) {
        longPath /= "very_long_directory_name";
    }

    std::filesystem::create_directories(longPath);
    auto testFile = longPath / "file.bin";

    Path path(testFile);
    PhysicalFile file(path, AccessMode::Write);

    // Should handle long paths gracefully
    EXPECT_TRUE(file.IsValid());
}
#endif

#ifdef LUMINE_PLATFORM_LINUX
TEST_F(PhysicalFileTest, LinuxSymlinks) {
    auto realFile = testDir / "real.bin";
    auto linkFile = testDir / "link.bin";

    // Create real file
    {
        std::ofstream ofs(realFile, std::ios::binary);
        ofs << "Real File";
    }

    // Create symlink
    std::filesystem::create_symlink(realFile, linkFile);

    // Open via symlink
    Path path(linkFile);
    PhysicalFile file(path, AccessMode::Read);

    EXPECT_TRUE(file.IsValid());
    EXPECT_EQ(file.Size(), 9);
}
#endif
```

---

## Performance Characteristics

### Benchmark Results (Estimated)

| Operation | Windows (NVMe SSD) | Linux (NVMe SSD) | Notes |
|-----------|-------------------|------------------|-------|
| Open file | 5-10 μs | 3-8 μs | Cached metadata |
| Read 4KB | 1-2 μs | 1-2 μs | OS page cache |
| Read 1MB | 50-100 μs | 40-80 μs | Sequential read |
| Read 100MB | 5-10 ms | 4-8 ms | ~10 GB/s |
| Write 4KB | 10-20 μs | 8-15 μs | Buffered write |
| Write 1MB | 200-400 μs | 150-300 μs | Write-back cache |
| Seek | <1 μs | <1 μs | No syscall (cached position) |

### Memory Usage

| Component | Size | Notes |
|-----------|------|-------|
| `PhysicalFile` object | 8 bytes | `std::unique_ptr<Impl>` |
| `Impl` struct (Windows) | 32 bytes | HANDLE + metadata |
| `Impl` struct (Linux) | 24 bytes | int fd + metadata |
| **Total per file** | **32-40 bytes** | Very lightweight |

### Optimization Opportunities

1. **Batch Reads/Writes** - Reduce syscall overhead
2. **Memory-Mapped Files** - For large random access (implement `MemoryMappedFile`)
3. **Async I/O** - Overlapped I/O on Windows, `io_uring` on Linux
4. **Direct I/O** - Bypass OS cache for known sequential patterns

---

## CMakeLists.txt Integration

```cmake
# Engine/Tools/src/VirtualFileSystem/File/CMakeLists.txt

# Platform-specific source selection
if(WIN32)
    # Windows doesn't need additional libraries (Win32 API is built-in)
elseif(UNIX AND NOT APPLE)
    # Linux: No additional libraries needed for POSIX
elseif(APPLE)
    # macOS: POSIX compatible
endif()

# Compile definitions
target_compile_definitions(LumineTools PRIVATE
    $<$<PLATFORM_ID:Windows>:LUMINE_PLATFORM_WINDOWS>
    $<$<PLATFORM_ID:Linux>:LUMINE_PLATFORM_LINUX>
    $<$<PLATFORM_ID:Darwin>:LUMINE_PLATFORM_MACOS>
)

# Large file support on Linux (64-bit offsets on 32-bit systems)
if(UNIX)
    target_compile_definitions(LumineTools PRIVATE
        _FILE_OFFSET_BITS=64
        _LARGEFILE64_SOURCE
    )
endif()
```

---

## Usage Examples

### Example 1: Load Texture File

```cpp
void TextureLoader::LoadTexture(const Path& path) {
    // Open file for reading
    PhysicalFile file(path, AccessMode::Read);

    if (!file.IsValid()) {
        LOG_ERROR("Failed to open texture: {}", path);
        return;
    }

    // Allocate buffer for entire file
    size_t fileSize = file.Size();
    std::vector<u8> buffer(fileSize);

    // Read entire file
    size_t bytesRead = file.Read(buffer.data(), fileSize);

    if (bytesRead != fileSize) {
        LOG_WARN("Partial read: {} of {} bytes", bytesRead, fileSize);
        buffer.resize(bytesRead);
    }

    // Decode texture (DDS, PNG, etc.)
    auto texture = DecodeTexture(buffer);
    UploadToGPU(texture);
}
```

### Example 2: Streaming Large Mesh

```cpp
void MeshLoader::StreamMesh(const Path& path) {
    PhysicalFile file(path, AccessMode::Read);

    if (!file.IsValid()) {
        return;
    }

    // Read header first (64 bytes)
    MeshHeader header;
    file.Read(&header, sizeof(header));

    // Stream vertex data in chunks
    const size_t chunkSize = 1024 * 1024;  // 1MB chunks
    std::vector<u8> chunk(chunkSize);

    for (size_t offset = sizeof(header); offset < file.Size(); offset += chunkSize) {
        size_t toRead = std::min(chunkSize, file.Size() - offset);
        file.Seek(offset);
        file.Read(chunk.data(), toRead);

        // Process chunk (upload to GPU staging buffer)
        ProcessVertexChunk(chunk.data(), toRead);
    }
}
```

### Example 3: Write Shader Cache

```cpp
void ShaderCache::SaveCompiledShader(const Path& path, const ShaderBytecode& bytecode) {
    PhysicalFile file(path, AccessMode::Write);

    if (!file.IsValid()) {
        LOG_ERROR("Failed to create cache file: {}", path);
        return;
    }

    // Write header
    ShaderCacheHeader header;
    header.magic = 0x53484452;  // 'SHDR'
    header.version = 1;
    header.bytecodeSize = bytecode.size;

    file.Write(&header, sizeof(header));

    // Write bytecode
    file.Write(bytecode.data, bytecode.size);

    LOG_INFO("Saved shader cache: {} ({} bytes)", path, bytecode.size);
}
```

---

## Conclusion

This implementation provides:

✅ **Cross-platform support** (Windows Win32, Linux POSIX)
✅ **Zero-overhead abstraction** (Pimpl hides platform details)
✅ **RAII resource management** (automatic file closing)
✅ **Move semantics** (efficient handle transfer)
✅ **Large file support** (64-bit offsets)
✅ **Unbuffered I/O** (predictable performance)
✅ **Graceful error handling** (no exceptions)
✅ **Comprehensive testing** (unit tests + platform-specific)

### Next Steps

1. Implement PhysicalFile.cpp based on this proposal
2. Add comprehensive unit tests
3. Profile with real-world asset sizes (100MB+ textures/meshes)
4. Consider adding async I/O support (future enhancement)
5. Implement MemoryMappedFile for even faster large file access
