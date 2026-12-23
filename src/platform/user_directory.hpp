#pragma once

#include <filesystem>

namespace encke
{
    // Where the user's own files go: one folder per user, outside any build,
    // so a clean rebuild or another preset finds them. %APPDATA%\encke\ on
    // Windows, ~/.local/share/encke/ on Linux. No organisation folder; SDL
    // makes the folder if it is missing. The working directory if SDL cannot.
    std::filesystem::path user_directory();
}
