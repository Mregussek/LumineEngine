#pragma once

#include <string>
#include <filesystem>
#include <initializer_list>

#include "Types.h"


namespace lumine::vfs
{

enum class PathDomain {
	None,       // Invalid
    Assets,     // Read-only: textures, models, shaders
    Shaders,    // May need runtime compilation
    Cache,      // Generated thumbnails, compiled shaders
    UserData,   // Save files, settings
    Temp,       // Temporary files
    Absolute,   // Direct filesystem access
};


class Path
{
public:

	explicit Path() = default;
    explicit Path(PathDomain domain, const std::string& relative);
	explicit Path(const std::filesystem::path& absolute);

    [[nodiscard]] const std::filesystem::path& GetAbsolute() const;
    [[nodiscard]] const std::string& GetRelative() const;
	[[nodiscard]] PathDomain GetDomain() const;

    [[nodiscard]] std::string GetFilename() const;
    [[nodiscard]] std::string GetExtension() const;

    Path Append(const std::string& append) const;
	[[nodiscard]] bool Compare(const Path& other) const;

    Path operator/(const std::string& append) const;
    bool operator==(const Path& other);

    std::string ToString() const;
    const char* c_str() const;

    void Normalize();

    [[nodiscard]] constexpr uint64_t Hash() const noexcept;

private:

	std::filesystem::path m_Absolute{};
	std::string m_Relative{}; // Relative to domain base path
    mutable uint64_t m_Hash{ 0 };
	PathDomain m_Domain{ PathDomain::None };

};

}


// Enable use in unordered containers
template<>
struct std::hash<lumine::vfs::Path> {
    size_t operator()(const lumine::vfs::Path& path) const noexcept {
        return path.Hash();
    }
};
