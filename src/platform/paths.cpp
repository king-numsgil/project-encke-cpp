#include "core/pch.hpp"

#include "platform/paths.hpp"

#include "platform/user_directory.hpp"

#ifndef NOMINMAX
#   define NOMINMAX   // libstdc++ defines it already, libc++ does not
#endif
#define WIN32_LEAN_AND_MEAN   // see dotnet.cpp
#include <windows.h>

namespace encke
{
    std::filesystem::path executable_directory()
    {
        std::wstring path(MAX_PATH, L'\0');
        for (;;)
        {
            DWORD const length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
            if (length < path.size())
            {
                path.resize(length);
                return std::filesystem::path{path}.parent_path();
            }
            path.resize(path.size() * 2);
        }
    }

    std::filesystem::path asset_directory()
    {
#if ENCKE_PACKAGED
        return executable_directory() / "assets";
#else
        return std::filesystem::path{ENCKE_ASSET_DIR};
#endif
    }

    std::filesystem::path cache_directory()
    {
#if ENCKE_PACKAGED
        return user_directory() / "cache";
#else
        return std::filesystem::path{ENCKE_CACHE_DIR};
#endif
    }

    std::filesystem::path settings_directory()
    {
#if ENCKE_PACKAGED
        return user_directory();
#else
        return executable_directory();
#endif
    }

    string utf8(std::filesystem::path const& path)
    {
        std::u8string const text = path.u8string();
        return string{reinterpret_cast<char const*>(text.data()), text.size()};
    }
}
