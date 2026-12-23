#include "core/pch.hpp"

#include "core/crash_report.hpp"
#include "core/log.hpp"

#include <fstream>
#include <sstream>

#include <catch2/catch_test_macros.hpp>

namespace encke
{
    TEST_CASE("a crash report has the fault, the sections and the end of the log", "[crash]")
    {
        std::filesystem::path const directory =
            std::filesystem::temp_directory_path() / "encke-crash-report-test" / "made for it";
        std::filesystem::remove_all(directory.parent_path());

        log::info("the last thing that happened");
        array<ReportSection, 1> const sections{{{.title = "the engine", .text = "physics step: 7"}}};
        optional<std::filesystem::path> const path =
            write_crash_report(directory, "System.Exception: no\nwhile testing", sections);
        REQUIRE(path.has_value());

        std::ostringstream text;
        text << std::ifstream{*path}.rdbuf();
        CHECK(text.str().contains("System.Exception: no\nwhile testing"));
        CHECK(text.str().contains("-- the engine --\nphysics step: 7"));
        CHECK(text.str().contains("the last thing that happened"));

        std::filesystem::remove_all(directory.parent_path());
    }

    TEST_CASE("the log keeps its last lines, oldest first", "[crash]")
    {
        for (int line = 0; line < 1000; ++line)
        {
            log::info("line %d of many", line);
        }
        vector<string> const lines = log::recent();
        REQUIRE(lines.size() >= 100);
        REQUIRE(lines.size() < 1000);
        CHECK(lines.back().ends_with("line 999 of many"));
        CHECK(lines[lines.size() - 100].ends_with("line 900 of many"));
        CHECK(lines.front().ends_with("line " + std::to_string(1000 - lines.size()) + " of many"));
    }
}
