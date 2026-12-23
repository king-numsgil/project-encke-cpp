#include "core/pch.hpp"

#include "platform/user_directory.hpp"

#include "core/log.hpp"

namespace encke
{
    std::filesystem::path user_directory()
    {
        char* const path = SDL_GetPrefPath("", "encke");
        if (path == nullptr)
        {
            log::sdl_error("SDL_GetPrefPath");
            return std::filesystem::path{};
        }
        // UTF-8, which a narrow string is not on Windows.
        std::filesystem::path const directory{std::u8string_view{reinterpret_cast<char8_t const*>(path)}};
        SDL_free(path);
        return directory;
    }
}
