#include "Path.h"
#include "LoggerTools.h"

#if LUMINE_WIN64
    #include <windows.h>
#else
    #error no supported platform
#endif

#include <algorithm>
#include <filesystem>


namespace lumine::vfs
{

Path::Path(PathDomain domain, const std::string& relative)
{
}


Path::Path(const std::filesystem::path& absolute)
{
}

const std::filesystem::path& Path::GetAbsolute() const
{
    return m_Absolute;
}


const std::string& Path::GetRelative() const
{
    return m_Relative;
}


PathDomain Path::GetDomain() const
{
    return m_Domain;
}


std::string Path::GetFilename() const
{
    return "";
}


std::string Path::GetExtension() const
{
    return "";
}


Path Path::Append(const std::string& append) const
{
    return Path{};
}


bool Path::Compare(const Path& other) const
{
    return false;
}


Path Path::operator/(const std::string& append) const
{
    return Append(append);
}


bool Path::operator==(const Path& other)
{   return Compare(other);

}


std::string Path::ToString() const
{
    return "";
}


const char* Path::c_str() const
{
    return "";
}


void Path::Normalize()
{
    std::string result(m_Relative);
    std::replace(result.begin(), result.end(), '\\', '/');

    auto new_end = std::unique(result.begin(), result.end(),
        [](char a, char b) { return a == '/' && b == '/'; });
    result.erase(new_end, result.end());

#ifdef LUMINE_WIN64
    // Optional: lowercase for case-insensitive matching, useful on Windows, may cause issues on Linux
    std::transform(result.begin(), result.end(), result.begin(), ::tolower);
#endif

    m_Relative = result;
}


static constexpr uint64_t ComputeHash(std::string_view str) noexcept {
    // FNV-1a 64-bit
    uint64_t hash = 14695981039346656037ULL;
    for (char c : str) {
        hash ^= static_cast<uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}


constexpr uint64_t Path::Hash() const noexcept {
    if (m_Hash == 0) [[unlikely]] {
        m_Hash = ComputeHash(m_Relative);
    }
    return m_Hash;
}

}
