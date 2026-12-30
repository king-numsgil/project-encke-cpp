#pragma once

#include <filesystem>

// GCC's `printf` archetype validates against MSVCRT when targeting MinGW, and
// MSVCRT has no %z -- so %zu draws "unknown conversion type character 'z'"
// followed by a bogus "too many arguments". This project targets UCRT, whose
// printf does support C99 conversions, so the GNU archetype is the accurate
// one. Changing the format strings instead would be fixing the wrong end.
#if defined(__MINGW32__) && defined(__GNUC__) && !defined(__clang__)
#   define ENCKE_PRINTF_FORMAT(fmt_index, first_arg) \
        __attribute__((format(gnu_printf, fmt_index, first_arg)))
#elif defined(__GNUC__) || defined(__clang__)
#   define ENCKE_PRINTF_FORMAT(fmt_index, first_arg) \
        __attribute__((format(printf, fmt_index, first_arg)))
#else
#   define ENCKE_PRINTF_FORMAT(fmt_index, first_arg)
#endif

namespace encke::log
{
    // Makes diagnostics unbuffered. Without this a crash mid-frame eats the
    // last few lines, which are usually the interesting ones.
    void init();

    // Writes every line from here on to a file as well, which the last run's
    // makes way for, renamed. For a build without a console. False if the file
    // cannot be written.
    bool open_file(std::filesystem::path const& path, std::filesystem::path const& previous);

    // Milliseconds since init(). Also drives the log timestamps.
    i64 elapsed_ms();

    // The last few hundred lines, oldest first, for a crash report.
    vector<string> recent();

    void info(char const* fmt, ...)  ENCKE_PRINTF_FORMAT(1, 2);
    void warn(char const* fmt, ...)  ENCKE_PRINTF_FORMAT(1, 2);
    void error(char const* fmt, ...) ENCKE_PRINTF_FORMAT(1, 2);

    // Vulkan calls that return a status rather than a pointer.
    void vk_error(char const* what, VkResult result);

    // SDL failures carry their detail in SDL_GetError().
    void sdl_error(char const* what);
}
