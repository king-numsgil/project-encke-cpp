#include "core/pch.hpp"

#include "scenario/runner.hpp"

#include <catch2/catch_test_macros.hpp>

#include <fstream>

namespace encke::scenario
{
    namespace
    {
        // Scenario files in a folder of their own, gone with it.
        struct Folder
        {
            std::filesystem::path path = std::filesystem::temp_directory_path() / "encke_runner_test";

            Folder() { std::filesystem::create_directories(path); }
            ~Folder()
            {
                std::error_code ignored;
                std::filesystem::remove_all(path, ignored);
            }

            Folder(Folder const&)            = delete;
            Folder& operator=(Folder const&) = delete;

            std::filesystem::path file(string const& name, string const& text) const
            {
                std::filesystem::path const out = path / (name + ".json");
                std::ofstream{out, std::ios::binary} << text;
                return out;
            }
        };

        constexpr char kTwoWaits[] = R"({"steps": [{"op": "wait", "frames": 2}, {"op": "wait", "frames": 0}]})";

        // A wait, as App runs it.
        StepResult run_wait(Runner const& runner, Step const& step)
        {
            return runner.step_frames() >= std::get<Wait>(step).frames ? StepResult::Done : StepResult::Running;
        }
    }

    TEST_CASE("a runner waits on a step for its frames, then runs out", "[scenario]")
    {
        Folder const                        folder;
        array<std::filesystem::path, 1> const files{{folder.file("waits", kTwoWaits)}};

        Runner runner;
        REQUIRE(runner.load(files, nullopt));
        CHECK_FALSE(runner.running());

        runner.start(0);
        CHECK(runner.running());
        CHECK(runner.output() == folder.path / "out" / "waits");

        auto const run = [&](Step const& step) { return run_wait(runner, step); };
        CHECK(runner.tick(run) == Runner::Tick::Waiting);
        runner.count_frame();
        CHECK(runner.tick(run) == Runner::Tick::Waiting);
        CHECK_FALSE(runner.out_of_steps());
        runner.count_frame();

        // The first ends, and the second waits for nothing.
        CHECK(runner.tick(run) == Runner::Tick::Finished);
        CHECK(runner.out_of_steps());
        CHECK_FALSE(runner.finish());
        CHECK_FALSE(runner.report_failures());
    }

    TEST_CASE("a failed step ends its scenario, and the next still runs", "[scenario]")
    {
        Folder const                        folder;
        array<std::filesystem::path, 2> const files{{folder.file("one", kTwoWaits), folder.file("two", kTwoWaits)}};

        Runner runner;
        REQUIRE(runner.load(files, folder.path / "captures"));

        runner.start(0);
        u32 ran = 0;
        CHECK(runner.tick([&](Step const&) {
            ++ran;
            return StepResult::Failed;
        }) == Runner::Tick::Finished);
        CHECK(ran == 1);
        REQUIRE(runner.finish());

        runner.start(runner.index() + 1);
        CHECK(runner.output() == folder.path / "captures" / "two");
        CHECK(runner.tick([](Step const&) { return StepResult::Done; }) == Runner::Tick::Finished);
        CHECK_FALSE(runner.finish());
        CHECK(runner.report_failures());
    }

    TEST_CASE("only the last scenario may hand over to the user", "[scenario]")
    {
        Folder const                folder;
        std::filesystem::path const waits = folder.file("waits", kTwoWaits);
        std::filesystem::path const hands = folder.file("hands", R"({"steps": [{"op": "interactive"}]})");

        Runner refused;
        CHECK_FALSE(refused.load(array<std::filesystem::path, 2>{{hands, waits}}, nullopt));

        Runner runner;
        REQUIRE(runner.load(array<std::filesystem::path, 2>{{waits, hands}}, nullopt));
        runner.start(1);
        CHECK(runner.tick([](Step const&) { return StepResult::Done; }) == Runner::Tick::HandedOver);
        CHECK_FALSE(runner.running());
    }
}
