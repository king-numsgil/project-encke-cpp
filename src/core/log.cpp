#include "core/pch.hpp"

#include "core/log.hpp"

#include <chrono>
#include <cstdarg>
#include <fstream>
#include <mutex>
#include <system_error>

namespace encke::log
{
    namespace
    {
        std::chrono::steady_clock::time_point g_start = std::chrono::steady_clock::now();

        // A ring once full; g_recent_next is its oldest line.
        constexpr size_t kRecentLines = 400;
        std::mutex       g_recent_mutex;
        vector<string>   g_recent;
        size_t           g_recent_next = 0;
        std::ofstream    g_file;   // under the same lock

        // Formatted whole, then written in one call: stderr is unbuffered,
        // so three separate writes from two threads could interleave
        // mid-line. The material loader logs from its worker.
        void emit(char const* level, char const* fmt, std::va_list args)
        {
            char line[1024];
            int  length = std::snprintf(line, sizeof(line), "[%6lld ms] [%s] ",
                                        static_cast<long long>(elapsed_ms()), level);
            if (length < 0)
            {
                return;
            }

            size_t const used = std::min(static_cast<size_t>(length), sizeof(line) - 1);
            int const    body = std::vsnprintf(line + used, sizeof(line) - used, fmt, args);
            size_t const end =
                body < 0 ? used : std::min(used + static_cast<size_t>(body), sizeof(line) - 2);

            line[end]     = '\n';
            line[end + 1] = '\0';
            std::fputs(line, stderr);

            std::lock_guard const lock{g_recent_mutex};
            if (g_file.is_open())
            {
                // Flushed, or a crash would eat the lines that say why.
                g_file.write(line, static_cast<std::streamsize>(end + 1));
                g_file.flush();
            }
            if (g_recent.size() < kRecentLines)
            {
                g_recent.emplace_back(line, end);
            }
            else
            {
                g_recent[g_recent_next].assign(line, end);
                g_recent_next = (g_recent_next + 1) % kRecentLines;
            }
        }
    }

    vector<string> recent()
    {
        std::lock_guard const lock{g_recent_mutex};
        vector<string>        lines;
        lines.reserve(g_recent.size());
        for (size_t i = 0; i < g_recent.size(); ++i)
        {
            lines.push_back(g_recent[(g_recent_next + i) % g_recent.size()]);
        }
        return lines;
    }

    i64 elapsed_ms()
    {
        auto const now = std::chrono::steady_clock::now();
        return std::chrono::duration_cast<std::chrono::milliseconds>(now - g_start).count();
    }

    void init()
    {
        g_start = std::chrono::steady_clock::now();

        // Everything goes to stderr so the ordering between levels is real
        // rather than an artefact of two independently buffered streams.
        std::setvbuf(stderr, nullptr, _IONBF, 0);
    }

    bool open_file(std::filesystem::path const& path, std::filesystem::path const& previous)
    {
        std::error_code error;
        std::filesystem::rename(path, previous, error);   // nothing to rename the first time

        std::lock_guard const lock{g_recent_mutex};
        g_file.open(path, std::ios::binary | std::ios::trunc);
        return g_file.is_open();
    }

    void info(char const* fmt, ...)
    {
        std::va_list args;
        va_start(args, fmt);
        emit("info", fmt, args);
        va_end(args);
    }

    void warn(char const* fmt, ...)
    {
        std::va_list args;
        va_start(args, fmt);
        emit("warn", fmt, args);
        va_end(args);
    }

    void error(char const* fmt, ...)
    {
        std::va_list args;
        va_start(args, fmt);
        emit("error", fmt, args);
        va_end(args);
    }

    void vk_error(char const* what, VkResult result)
    {
        error("%s failed: VkResult %d", what, static_cast<int>(result));
    }

    void sdl_error(char const* what)
    {
        error("%s failed: %s", what, SDL_GetError());
    }
}
