#pragma once

#include "mods/wire.generated.hpp"

#include <filesystem>

namespace encke::mods
{
    struct ModPaths
    {
        // ModHost.dll and Encke.Api.dll.
        std::filesystem::path managed;

        // A folder for each mod.
        std::filesystem::path mods;

        // Both beside the executable, where the build puts them.
        static ModPaths beside_executable();
    };

    // The engine's functions, for .NET to call.
    wire::EngineApi const& engine_api();

    // The mods, the game among them, and the .NET that runs them. main() owns
    // it, outside the App: the mods load before there is a window and hear of
    // the end while the App still stands, and .NET ends the process once the
    // App is gone. docs/mods.md has the order. Main thread only.
    class ModHost
    {
    public:
        ModHost() = default;

        ModHost(ModHost const&)            = delete;
        ModHost& operator=(ModHost const&) = delete;

        // Starts .NET and loads every mod. False if any of it failed, having
        // logged why; the game is a mod, so there is no going on without.
        // The tests pass an `engine` of their own to see what mods call.
        bool start(ModPaths const& paths, wire::EngineApi const& engine = engine_api());

        // Starts the mods' client half, which draws `displays`' pages. Once,
        // before draw_client(). False if a mod threw; fault() has it.
        bool start_client(span<wire::DisplayInfo const> displays);

        // Has the pages drawn, into the frame's displays, where they stay
        // until the next call. False if one threw: the game is to stop, and
        // fault() says why.
        bool draw_client(wire::ClientFrame const& frame) const;

        // Every display back to the page it started with.
        void reset_client() const;

        // All that .NET could tell of the exception that made one of the
        // above fail, for a crash report. Empty if none did: mistakes in a
        // mod.json are in the log only.
        static string const& fault();

        // Tells the mods the game is ending. False if one threw. Nothing if
        // they never loaded.
        bool shutdown();

        // Ends the process, in place of returning from main: .NET's handlers
        // for a process ending run only this way. Everything in main's scope
        // is left undestroyed, so whatever must be torn down already is.
        [[noreturn]] void exit(int code);

    private:
        wire::ManagedApi managed_{};
    };
}
