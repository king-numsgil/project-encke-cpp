#include "core/pch.hpp"

#include "mods/mod_host.hpp"

#include <algorithm>

#include <catch2/catch_test_macros.hpp>

// The boundary, against the real .NET and the real ModHost.dll. What ModHost
// decides without the engine is tested in managed/Tests.
//
// .NET starts once a process and cannot stop, so in a run of the whole binary
// these share it: each loads its own mods into the same one.

namespace encke::mods
{
    namespace
    {
        struct Line
        {
            wire::LogLevel level;
            string         text;
        };

        vector<Line> g_lines;

        void record(wire::LogLevel level, char const* text, i32 length) noexcept
        {
            g_lines.push_back(Line{.level = level, .text = string{text, static_cast<size_t>(length)}});
        }

        string g_fault;

        void record_fault(char const* text, i32 length) noexcept
        {
            g_fault.assign(text, static_cast<size_t>(length));
        }

        constexpr wire::EngineApi kRecorder{.log = record, .fault = record_fault};

        // The torchship's displays.
        constexpr array<wire::DisplayInfo, 2> kDisplays{{
            {.name = "MFD_L", .name_length = 5, .width = 512.0f, .height = 512.0f},
            {.name = "MFD_C", .name_length = 5, .width = 512.0f, .height = 512.0f},
        }};

        constexpr wire::ShipData ship_at(f64 speed)
        {
            return wire::ShipData{.altitude = 0.0, .speed = speed, .vertical_speed = 0.0, .throttle = 0.0,
                                  .engine_g = 0.0, .pitch_rate = 0.0, .yaw_rate = 0.0, .roll_rate = 0.0,
                                  .boost = false, .assist = true};
        }

        // One frame of a ship at `speed`, the left display going `next` pages
        // on, and what the pages drew.
        struct Frame
        {
            array<wire::DisplayFrame, 2> displays{};
            bool                         drawn = false;

            Frame(ModHost const& host, f64 speed, i32 next)
            {
                wire::ShipData const ship = ship_at(speed);
                displays[0].next_page     = next;
                drawn                     = host.draw_client(wire::ClientFrame{
                                        .live          = &ship,
                                        .held          = &ship,
                                        .displays      = displays.data(),
                                        .display_count = static_cast<i32>(displays.size()),
                });
            }

            string text(size_t display) const
            {
                wire::DisplayFrame const& frame = displays[display];
                return string{frame.text, static_cast<size_t>(frame.text_length)};
            }
        };

        bool start(ModHost& host, char const* set)
        {
            g_lines.clear();
            g_fault.clear();
            ModPaths paths = ModPaths::beside_executable();
            paths.mods     = paths.mods.parent_path() / "test-mods" / set;
            return host.start(paths, kRecorder);
        }

        // Which line has `text` in it, counted from the first; -1 for none.
        i64 line_with(string_view text, wire::LogLevel level)
        {
            auto const found = std::ranges::find_if(g_lines, [&](Line const& line) {
                return line.level == level && line.text.contains(text);
            });
            return found == g_lines.end() ? -1 : found - g_lines.begin();
        }

        bool said(string_view text, wire::LogLevel level = wire::LogLevel::Info)
        {
            return line_with(text, level) >= 0;
        }

        bool complained(string_view text)
        {
            return said(text, wire::LogLevel::Error);
        }
    }

    TEST_CASE("the guides' example mods load, use each other and shut down", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, "good"));

        CHECK(said("[hello] Hello, world!"));
        // Polite calls Hello's code, so both must see one Hello.dll.
        CHECK(said("[polite] Hello, pilot! How are you?"));
        CHECK(line_with("[hello]", wire::LogLevel::Info) < line_with("[polite]", wire::LogLevel::Info));

        CHECK(host.shutdown());
        CHECK(said("[hello] Goodbye!"));
    }

    TEST_CASE("a mod that dereferences null as it loads stops the start, and only that", "[mods]")
    {
        ModHost host;
        CHECK_FALSE(start(host, "throws"));
        CHECK(complained("b_null failed to load: Object reference not set"));
        CHECK(g_fault.starts_with("System.NullReferenceException"));
        CHECK(g_fault.contains("mod: b_null 1.0.0"));
        CHECK(g_fault.contains("NullMod.cs:line"));
        CHECK(said("[a_fine] shut down"));

        // The runtime is none the worse.
        ModHost next;
        CHECK(start(next, "good"));
        CHECK(next.shutdown());
    }

    TEST_CASE("a mod's pages draw what the engine reads back, and step round", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, "good"));
        REQUIRE(host.start_client(kDisplays));

        // The guide's gauge asks for the left display; nobody for the other.
        Frame const first{host, 12.5, 0};
        REQUIRE(first.drawn);
        CHECK(first.text(0).contains("12.5"));
        CHECK(first.displays[0].command_count > 1);
        CHECK(first.displays[0].commands[0].colour >> 24 == 255);
        CHECK(first.displays[1].command_count == 0);
        CHECK(first.displays[1].back == 0xff00'0000);

        // It is the only page there is, so the next is itself.
        CHECK(Frame{host, 99.0, 1}.text(0).contains("99.0"));
        host.reset_client();
        CHECK(Frame{host, 7.0, 0}.text(0).contains("7.0"));
        CHECK(g_fault.empty());
        CHECK(host.shutdown());
    }

    TEST_CASE("a page that throws fails the frame and tells everything it can", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, "page_throws"));
        REQUIRE(host.start_client(kDisplays));
        CHECK(Frame{host, 50.0, 0}.drawn);
        CHECK(g_fault.empty());

        CHECK_FALSE(Frame{host, 150.0, 0}.drawn);
        CAPTURE(g_fault);
        CHECK(g_fault.starts_with("System.InvalidOperationException: too fast"));
        CHECK(g_fault.contains("while drawing the page brittle:speed on MFD_C"));
        CHECK(g_fault.contains("mod: brittle 1.2.3"));
        CHECK(g_fault.contains("BrittleMod.cs:line"));                  // where
        CHECK(g_fault.contains("System.ArgumentException: the cause"));   // the inner one
        CHECK(g_fault.contains("limit = 100"));                          // its Data
        CHECK(g_fault.contains("Speed: 150, 150"));
        CHECK(g_fault.contains("Text \"SPEED\" at (10, 20)"));           // how far it got
        CHECK(complained("too fast"));

        CHECK(host.shutdown());
    }

    TEST_CASE("a mod that throws at the end is logged, and shutdown says so", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, "shutdown_throws"));
        CHECK_FALSE(host.shutdown());
        CHECK(complained("grumpy threw as the game ended: System.InvalidOperationException: not yet"));
        // Already told.
        CHECK(host.shutdown());
    }

    TEST_CASE("every mistake in the mods is told at once", "[mods]")
    {
        ModHost host;
        CHECK_FALSE(start(host, "bad"));
        CHECK(complained("broken: mod.json: \"version\" is \"one\""));
        CHECK(complained("broken: mod.json: \"dependencies.nowhere\" is \"1.0\""));
        CHECK(complained("lonely wants nobody 1.0.0, which is not installed"));
    }

    TEST_CASE("a mods folder that is not there is a failure", "[mods]")
    {
        ModHost host;
        CHECK_FALSE(start(host, "no such set"));
        CHECK(complained("there is no mods folder"));
        // Never loaded, so nothing to end.
        CHECK(host.shutdown());
    }

    TEST_CASE("the engine's own log takes what .NET sends", "[mods]")
    {
        // Longer than a line of the log, and with what printf would read.
        string const text(5000, '%');
        engine_api().log(wire::LogLevel::Info, text.data(), static_cast<i32>(text.size()));
    }
}
