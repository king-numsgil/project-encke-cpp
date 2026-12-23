#include "core/pch.hpp"

#include "config/load.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <cstdlib>

namespace encke::config
{
    namespace
    {
        // The engine's own files, before any test asks for a value: tests run
        // on what the app runs on.
        class LoadConfig : public Catch::EventListenerBase
        {
        public:
            using Catch::EventListenerBase::EventListenerBase;

            void testRunStarting(Catch::TestRunInfo const&) override
            {
                if (!load(std::filesystem::path{ENCKE_ASSET_DIR} / "config"))
                {
                    std::exit(EXIT_FAILURE);
                }
            }
        };

        constexpr char kTerrain[] = R"({
            // A comment.
            "finest_lod": 1, "split_factor": 2.5, "cull_factor": 2.0,
            "surface_map_lod": 16, "impostor_hysteresis": 1.25
        })";
    }

    CATCH_REGISTER_LISTENER(LoadConfig)

    TEST_CASE("a config file reads, comments and all", "[config]")
    {
        optional<Terrain> const terrain = parse_terrain(kTerrain, "test");
        REQUIRE(terrain.has_value());
        CHECK(terrain->finest_lod == 1);
        CHECK(terrain->split_factor == 2.5);
    }

    TEST_CASE("a config file lacking a key, or with one too many, is refused", "[config]")
    {
        CHECK_FALSE(parse_terrain(R"({"finest_lod": 1, "split_factor": 2.5, "cull_factor": 2.0,
                                      "surface_map_lod": 16})", "test").has_value());
        CHECK_FALSE(parse_terrain(R"({"finest_lod": 1, "split_factor": 2.5, "cull_factor": 2.0,
                                      "surface_map_lod": 16, "impostor_hysteresis": 1.25,
                                      "split_facter": 3.0})", "test").has_value());
    }

    TEST_CASE("a config value the engine cannot run on is refused", "[config]")
    {
        CHECK_FALSE(parse_terrain(R"({"finest_lod": 1, "split_factor": 0.0, "cull_factor": 2.0,
                                      "surface_map_lod": 16, "impostor_hysteresis": 1.25})", "test").has_value());
    }
}
