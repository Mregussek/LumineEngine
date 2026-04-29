
#include "PhysicalFile.h"
#include "LoggerTools.h"
#include "Platform/Platform.h"

#if LUMINE_WIN64
	#define WIN32_LEAN_AND_MEAN
	#include <windows.h>
#elif LUMINE_LINUX
	#include <fcntl.h>
	#include <unistd.h>
	#include <sys/stat.h>
	#include <cerrno>
#else
	#error "Unsupported platform for PhysicalFile.cpp"
#endif


namespace lumine::vfs
{

// ============================================================================
// WindowsPhysicalFile Impl Interface
// ============================================================================


class WindowsPhysicalFile : public IFile
{
#if LUMINE_WIN64
	HANDLE fileHandle{ INVALID_HANDLE_VALUE };
#endif
	size_t fileSize{ 0 };
	size_t currentPosition{ 0 };
	AccessMode accessMode{ AccessMode::Read };
	bool isValid{ false };
	bool isReadable{ false };
	bool isWritable{ false };


	WindowsPhysicalFile(const Path& path, AccessMode mode)
		: accessMode(mode)
	{
		OpenFile(path);
	}

	~WindowsPhysicalFile()
	{
		CloseFile();
	}

	void OpenFile(const Path& path)
	{
#if LUMINE_WIN64
		DWORD desiredAccess{ 0 };
		DWORD shareMode{ 0 };
		DWORD creationDisposition{ 0 };

		switch (accessMode)
		{
		case AccessMode::Read:
			desiredAccess = GENERIC_READ;
			shareMode = FILE_SHARE_READ;
			creationDisposition = OPEN_EXISTING;
			break;
		case AccessMode::Write:
			desiredAccess = GENERIC_WRITE;
			shareMode = 0;  // exlusive access
			creationDisposition = CREATE_ALWAYS;
			break;
		case AccessMode::ReadWrite:
			desiredAccess = GENERIC_READ | GENERIC_WRITE;
			shareMode = 0;  // exclusive access
			creationDisposition = OPEN_ALWAYS;
			break;
		}

		fileHandle = CreateFileW(
			path.GetAbsolute().wstring().c_str(),
			desiredAccess,
			shareMode,
			nullptr,
			creationDisposition,
			FILE_ATTRIBUTE_NORMAL,
			nullptr
		);

		if (fileHandle == INVALID_HANDLE_VALUE)
		{
			ErrorCode errorCode = platform::GetLastError();
			LoggerTools::error("Failed to open file: {} (Win32 error: {})", path.ToString(), errorCode);
			return;
		}

		LARGE_INTEGER size{};
		BOOL gotFileSize = GetFileSizeEx(fileHandle, &size);
		if (gotFileSize == 0)
		{
			ErrorCode errorCode = platform::GetLastError();
			LoggerTools::error("Failed to get file size: {} (Win32 error: {})", path.ToString(), errorCode);
			CloseFile();
			return;
		}

		fileSize = static_cast<size_t>(size.QuadPart);
		currentPosition = 0;
		isValid = true;

		LoggerTools::trace("Opened file: {} (size: {} bytes, mode: {})", path.ToString(), fileSize, accessMode);
#endif
	}

	void CloseFile()
	{
#if LUMINE_WIN64
		if (fileHandle != INVALID_HANDLE_VALUE)
		{
			CloseHandle(fileHandle);
			fileHandle = INVALID_HANDLE_VALUE;
			isValid = false;
		}
#endif LUMINE_WIN64
	}

	size_t Read(void* buffer, size_t size) override
	{
		if (not (isValid and buffer != nullptr and size != 0 and IsReadMode(accessMode)))
		{
			LoggerTools::warning("Invalid read operation");
			return 0;
		}

#if LUMINE_WIN64
		DWORD bytesRead{ 0 };
		BOOL readResult = ReadFile(
			fileHandle,
			buffer,
			static_cast<DWORD>(size),
			&bytesRead,
			nullptr
		);

		if (FAILED(readResult))
		{
			ErrorCode errorCode = platform::GetLastError();
			LoggerTools::error("Failed to read from file (Win32 error: {})", errorCode);
			return 0;
		}

		currentPosition += bytesRead;
		return static_cast<size_t>(bytesRead);
#else
		LoggerTools::warning("Read operation not supported on this platform");
		return 0;
#endif
	}

	size_t Write(const void* buffer, size_t size) override
	{
		if (not (isValid and buffer != nullptr and size != 0 and IsWriteMode(accessMode)))
		{
			LoggerTools::warning("Invalid write operation");
			return 0;
		}

#if LUMINE_WIN64
		DWORD bytesWritten{ 0 };
		BOOL writeResult = WriteFile(
			fileHandle,
			buffer,
			static_cast<DWORD>(size),
			&bytesWritten,
			nullptr
		);

		if (FAILED(writeResult))
		{
			ErrorCode errorCode = platform::GetLastError();
			LoggerTools::error("Failed to write to file (Win32 error: {})", errorCode);
			return 0;
		}

		currentPosition += bytesWritten;
		if (currentPosition > fileSize)
		{
			fileSize = currentPosition;
		}

		return static_cast<size_t>(bytesWritten);
#else
		LoggerTools::warning("Write operation not supported on this platform");
		return 0;
#endif
	}

	bool Seek(size_t position) override
	{
		if (not isValid)
		{
			LoggerTools::warning("Invalid seek operation");
			return false;
		}

#if LUMINE_WIN64
		LARGE_INTEGER offset{};
		offset.QuadPart = static_cast<LONGLONG>(position);

		BOOL seekResult = SetFilePointerEx(
			fileHandle,
			offset,
			nullptr,
			FILE_BEGIN
		);

		if (FAILED(seekResult))
		{
			ErrorCode errorCode = platform::GetLastError();
			LoggerTools::error("Failed to seek in file (Win32 error: {})", errorCode);
			return false;
		}

		currentPosition = position;
		return true;
#else
		LoggerTools::warning("Seek operation not supported on this platform");
		return false;
#endif
	}

	size_t Tell() const override
	{
		return currentPosition;
	}

	size_t Size() const override
	{
		return fileSize;
	}

	[[nodiscard]] bool IsValid() const noexcept override
	{
		return isValid;
	}

	[[nodiscard]] bool IsReadable() const noexcept override
	{
		return IsReadMode(accessMode);
	}

	[[nodiscard]] bool IsWritable() const noexcept override
	{
		return IsWriteMode(accessMode);
	}

};


// ============================================================================
// PhysicalFile Public Interface
// ============================================================================


PhysicalFile::PhysicalFile(const Path& path, AccessMode mode)
{
	if constexpr (LUMINE_WIN64)
	{
		m_pImpl = std::make_unique<WindowsPhysicalFile>(path, mode);

	}
	else if constexpr (LUMINE_LINUX)
	{
		LoggerTools::critical("PhysicalFile is not yet implemented on Linux");
	}
	else
	{
		LoggerTools::critical("PhysicalFile is not implemented on this platform");
	}
}


PhysicalFile::PhysicalFile(PhysicalFile&& other) noexcept
	: m_pImpl(std::move(other.m_pImpl))
{
}


PhysicalFile& PhysicalFile::operator=(PhysicalFile&& other) noexcept
{
	if (this != &other)
	{
		m_pImpl = std::move(other.m_pImpl);
	}
	return *this;
}


size_t PhysicalFile::Read(void* buffer, size_t size)
{
	return m_pImpl ? m_pImpl->Read(buffer, size) : 0;
}


size_t PhysicalFile::Write(const void* buffer, size_t size)
{
	return m_pImpl ? m_pImpl->Write(buffer, size) : 0;
}


bool PhysicalFile::Seek(size_t position)
{
	return m_pImpl ? m_pImpl->Seek(position) : false;
}

size_t PhysicalFile::Tell() const
{
	return m_pImpl ? m_pImpl->Tell() : 0;
}

size_t PhysicalFile::Size() const
{
	return m_pImpl ? m_pImpl->Size() : 0;
}

bool PhysicalFile::IsValid() const noexcept
{
	return m_pImpl && m_pImpl->IsValid();
}


bool PhysicalFile::IsReadable() const noexcept
{
	return m_pImpl && m_pImpl->IsReadable();
}

bool PhysicalFile::IsWritable() const noexcept
{
	return m_pImpl && m_pImpl->IsWritable();
}

}
