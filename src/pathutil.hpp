#pragma once
#include <filesystem>
#include <string>

// Paths inside the compiler are UTF-8 strings; these convert at the boundary with the file system, which on Windows
// would otherwise read them as the ANSI code page and mangle or reject Cyrillic names.
inline std::filesystem::path pathFromUtf8(const std::string &text)
{
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t *>(text.data()), text.size()));
}

inline std::string utf8Of(const std::filesystem::path &path)
{
    std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

inline std::string genericUtf8Of(const std::filesystem::path &path)
{
    std::u8string text = path.generic_u8string();
    return std::string(text.begin(), text.end());
}
