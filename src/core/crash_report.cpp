#include "core/pch.hpp"

#include "core/crash_report.hpp"

#include "core/log.hpp"
#include "core/memory.hpp"
#include "platform/paths.hpp"

#include <ctime>
#include <fstream>
#include <ranges>
#include <system_error>

namespace encke
{
    namespace
    {
        string now(char const* format)
        {
            std::time_t const time = std::time(nullptr);
            // The main thread's alone, so the shared buffer will do.
            std::tm const* const local = std::localtime(&time);
            array<char, 64>      text{};
            size_t const length = local == nullptr ? 0 : std::strftime(text.data(), text.size(), format, local);
            return string{text.data(), length};
        }

        string_view first_line(string_view text)
        {
            string_view const line = text.substr(0, text.find('\n'));
            return line.ends_with('\r') ? line.substr(0, line.size() - 1) : line;
        }
    }

    optional<std::filesystem::path> write_crash_report(std::filesystem::path const& directory, string_view fault,
                                                       span<ReportSection const> sections)
    {
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        std::filesystem::path const path = directory / ("crash-" + now("%Y%m%d-%H%M%S") + ".txt");

        std::ofstream file{path, std::ios::binary};
        file << "Encke crash report, " << now("%Y-%m-%d %H:%M:%S") << "\n\n" << fault << '\n';
        for (ReportSection const& section : sections)
        {
            file << "\n-- " << section.title << " --\n" << section.text << '\n';
        }

#if defined(NDEBUG)
        constexpr char const* kBuild = "release";
#else
        constexpr char const* kBuild = "debug";
#endif
        // Clang's says that it is Clang; GCC's is a number.
#if defined(__clang__)
        constexpr char const* kCompiler = __VERSION__;
#else
        constexpr char const* kCompiler = "GCC " __VERSION__;
#endif
        file << "\n-- build --\n" << kBuild << ", " << kCompiler << "\nallocator: " << memory::backend_name() << '\n';

        file << "\n-- the end of the log --\n";
        for (string const& line : log::recent())
        {
            file << line << '\n';
        }

        file.close();
        if (!file)
        {
            log::error("cannot write the crash report %s", utf8(path).c_str());
            return nullopt;
        }
        log::error("crash report: %s", utf8(path).c_str());
        return path;
    }

    void show_crash(string_view fault, optional<std::filesystem::path> const& report)
    {
        string text{"Encke has stopped.\n\n"};
        text += first_line(fault);
        text += report.has_value() ? "\n\nThe full report, to send to whoever can fix it, is in\n" + utf8(*report)
                                   : string{"\n\nThe report could not be written; the log has it."};
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Encke", text.c_str(), nullptr);
    }

    void show_failure()
    {
        string text{"Encke could not go on.\n\n"};
        for (string const& line : std::views::reverse(log::recent()))
        {
            constexpr string_view kLevel = "[error] ";
            if (size_t const at = line.find(kLevel); at != string::npos)
            {
                text += line.substr(at + kLevel.size()) + "\n\n";
                break;
            }
        }
        text += "If that is about Vulkan or the GPU, try a newer graphics driver first. Otherwise, send encke.log, which "
                "is beside encke.exe, to whoever gave you the game.";
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Encke", text.c_str(), nullptr);
    }
}
