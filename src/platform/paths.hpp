#pragma once

#include <filesystem>

// Where the engine's files are. A build for this machine reads the source tree
// and writes beside the executable; one to send to people (ENCKE_PACKAGED, the
// `package` preset) reads beside the executable, and writes all but its log to
// the user's folder. All are good before SDL has its allocator: the user's
// folder is SDL_GetPrefPath's, which keeps nothing, unlike SDL_GetBasePath.
namespace encke
{
    std::filesystem::path executable_directory();

    // assets/: textures, models, config and the default bindings.
    std::filesystem::path asset_directory();

    // What a run computes once and keeps: baked surface maps.
    std::filesystem::path cache_directory();

    // Where imgui.ini and the input logs go: in a package, user_directory().
    std::filesystem::path settings_directory();

    // UTF-8, which SDL and ImGui take and a narrow path is not on Windows.
    string utf8(std::filesystem::path const& path);
}
