#include "core/pch.hpp"

#include "app.hpp"
#include "config/load.hpp"
#include "core/crash_report.hpp"
#include "core/log.hpp"
#include "mods/mod_host.hpp"
#include "platform/input_probe.hpp"
#include "platform/paths.hpp"
#include "platform/user_directory.hpp"
#include "scenario/scenario.hpp"
#include "terrain/benchmark.hpp"

#include <filesystem>
#include <system_error>

int main(int argc, char** argv)
{
    encke::AppOptions options;

    // First: the options below log their mistakes.
    encke::log::init();

    // A package has no console, so its log is a file beside it, or in the
    // user's folder if it was unpacked where it may not write.
    if constexpr (ENCKE_PACKAGED)
    {
        std::filesystem::path const here = encke::executable_directory();
        if (!encke::log::open_file(here / "encke.log", here / "encke-previous.log"))
        {
            std::filesystem::path const user = encke::user_directory();
            encke::log::open_file(user / "encke.log", user / "encke-previous.log");
        }
    }

    // --headless and --sweep run the benchmarks without a window or a
    // Vulkan device.
    for (int i = 1; i < argc; ++i)
    {
        string_view const option{argv[i]};

        // An option that is not known, or has lost what it takes, stops the
        // run: let through, a mistyped --scenario started the game for
        // somebody to play, and a run nobody watches never ended.
        if ((option == "--scenario" || option == "--out" || option == "--scene") && i + 1 >= argc)
        {
            encke::log::error("%s needs something after it", argv[i]);
            return EXIT_FAILURE;
        }
        if (option == "--scenario")
        {
            options.scenarios.emplace_back(argv[++i]);
            continue;
        }
        if (option == "--out")
        {
            options.output = std::filesystem::path{argv[++i]};
            continue;
        }
        // The scene to start in when no scenario says: space, the default,
        // or the field with its terrain.
        if (option == "--scene")
        {
            string_view const name{argv[++i]};
            if (name != "space" && name != "field")
            {
                encke::log::error("--scene is space or field, not \"%s\"", argv[i]);
                return EXIT_FAILURE;
            }
            options.scene = name == "field" ? encke::SceneKind::Field : encke::SceneKind::Space;
            continue;
        }
        // Before anything reads it: every baked surface map goes, and this
        // run bakes its own.
        if (string_view{argv[i]} == "--clear-cache")
        {
            std::filesystem::path const cache = encke::cache_directory();
            std::error_code             error;
            std::uintmax_t const        removed = std::filesystem::remove_all(cache, error);
            if (error)
            {
                encke::log::error("could not clear %s: %s", encke::utf8(cache).c_str(), error.message().c_str());
            }
            else
            {
                encke::log::info("cleared %s, %llu entries", encke::utf8(cache).c_str(),
                                 static_cast<unsigned long long>(removed));
            }
            continue;
        }
        if (string_view{argv[i]} == "--input-probe")
        {
            return encke::run_input_probe();
        }
        if (string_view{argv[i]} == "--headless")
        {
            return encke::terrain::run_benchmark();
        }
        if (string_view{argv[i]} == "--sweep")
        {
            u32 chunks  = 100'000;
            u32 threads = 0;
            for (int j = i + 1; j < argc; ++j)
            {
                if (string_view{argv[j]} == "--threads" && j + 1 < argc)
                {
                    threads = static_cast<u32>(std::strtoul(argv[++j], nullptr, 10));
                }
                else
                {
                    chunks = static_cast<u32>(std::strtoul(argv[j], nullptr, 10));
                }
            }
            return encke::terrain::run_sweep(chunks, threads);
        }

        encke::log::error("%s is not an option; there are --scenario, --out, --scene, --clear-cache, --input-probe, "
                          "--headless and --sweep",
                          argv[i]);
        return EXIT_FAILURE;
    }

    // Before the App, whose members are made from it.
    if (!encke::config::load(encke::asset_directory() / "config"))
    {
        if constexpr (ENCKE_PACKAGED)
        {
            encke::show_failure();
        }
        return EXIT_FAILURE;
    }

    // A scenario may want other mods than the game's. The App reads the files
    // again, by when it is too late for that.
    encke::mods::ModPaths mod_paths = encke::mods::ModPaths::beside_executable();
    if (!options.scenarios.empty())
    {
        optional<encke::scenario::Scenario> const first = encke::scenario::load(options.scenarios.front());
        if (!first.has_value())
        {
            return EXIT_FAILURE;
        }
        if (first->settings.mods.has_value())
        {
            mod_paths.mods = mod_paths.mods.parent_path() / "test-mods" / *first->settings.mods;
        }
    }

    // Before the App as well, so a mod that cannot load stops the run before
    // a window opens.
    encke::mods::ModHost            mods;
    int                             code = EXIT_FAILURE;
    optional<std::filesystem::path> crash_report;
    bool const                      loaded = mods.start(mod_paths);
    if (loaded)
    {
        // Destructors tear down Vulkan then SDL; init failure is handled by
        // the same path, since every shutdown checks its handle first. In a
        // scope of its own, so all of it is gone before .NET ends the process.
        encke::App app;
        if (app.init(options, mods))
        {
            code = app.run();
        }
        crash_report = app.crash_report();

        // While the engine is still up, for what mods want to save.
        if (!mods.shutdown())
        {
            code = EXIT_FAILURE;
        }
    }

    // A mod stopped the game. Whoever started it by a double click has no log
    // to look at, so they are told once the window has gone. Nobody is there
    // to answer under a scenario.
    if (options.scenarios.empty() && (!loaded || !encke::mods::ModHost::fault().empty()))
    {
        // A mistake in a mod.json is no exception, and is in the log alone.
        string const fault = encke::mods::ModHost::fault().empty()
                                 ? string{"The mods could not be loaded. The end of the log says why."}
                                 : encke::mods::ModHost::fault();
        if (!loaded)
        {
            crash_report = encke::write_crash_report(encke::user_directory() / "crashes", fault, {});
        }
        encke::show_crash(fault, crash_report);
    }
    else if (ENCKE_PACKAGED && options.scenarios.empty() && code != EXIT_SUCCESS)
    {
        encke::show_failure();
    }

    // Not a return: .NET's own shutdown runs only if it ends the process.
    mods.exit(code);
}
