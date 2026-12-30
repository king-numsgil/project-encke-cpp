#pragma once

#include <filesystem>

namespace encke
{
    // One part of a report, such as the engine's state.
    struct ReportSection
    {
        string title;
        string text;
    };

    // Everything known about why the game is stopping, in one text file to be
    // sent to whoever can fix it: `fault`, whose first line says what
    // happened, then `sections`, the build and the log's last lines. Named
    // crash-<date>-<time>.txt in `directory`, which is made if missing. Logs
    // where it went and returns that, or nullopt if it cannot be written; the
    // fault is in the log either way.
    optional<std::filesystem::path> write_crash_report(std::filesystem::path const& directory, string_view fault,
                                                       span<ReportSection const> sections);

    // Tells the player, in a box of its own, that the game has stopped, and
    // where the report is. Waits until it is closed, so never under a
    // scenario, and only with the game's window gone.
    void show_crash(string_view fault, optional<std::filesystem::path> const& report);

    // The same for a start or a run that failed without a mod's fault, such as
    // for want of a graphics card that will do: the last error in the log. For
    // a package, which has no console to read it in.
    void show_failure();
}
