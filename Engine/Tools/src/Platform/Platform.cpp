
#include "Platform.h"
#include "LoggerTools.h"

#if LUMINE_WIN64
	#define WIN32_LEAN_AND_MEAN
	#include <windows.h>
#elif LUMINE_LINUX
	#include <fcntl.h>
	#include <unistd.h>
	#include <sys/stat.h>
	#include <cerrno>
#else
	#error "Unsupported platform for Platform.cpp"
#endif


namespace lumine::platform
{

ErrorCode GetLastError()
{
	if constexpr (LUMINE_WIN64)
	{
		DWORD error = GetLastError();
		switch (error)
		{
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
	}
	else if constexpr (LUMINE_LINUX)
	{
		switch (errno)
		{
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
	}
	else
	{
		LoggerTools::critical("GetLastFileError called on unsupported platform");
		return ErrorCode::IOError;
	}
}

}
