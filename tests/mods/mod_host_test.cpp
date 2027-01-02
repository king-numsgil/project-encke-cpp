#include "core/pch.hpp"

#include "mods/mod_host.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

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

        // The ships of the game that began last, and what else there is.
        struct Ship
        {
            u32            id    = 0;
            u32            owner = 0;
            bool           flown = false;
            f64            mass  = 0.0;
            i32            around = -1;
            f64vec3        position{0.0};
            f64quat        rotation{1.0, 0.0, 0.0, 0.0};
            vector<string> files;
            vector<string> nodes;
            bool           seat = false;
        };

        vector<Ship> g_ships;
        u32          g_stars  = 0;
        u32          g_bodies = 0;
        f64          g_moon   = 0.0;   // how far round the Moon is, its mean anomaly

        void record_star(wire::StarSpawn const*) noexcept
        {
            ++g_stars;
        }

        void record_body(wire::BodySpawn const* body) noexcept
        {
            g_bodies += body->radius > 0.0 ? 1u : 0u;
            // The Moon is the second, and the guide's moonlet the third.
            g_moon = g_bodies == 2 && body->orbit != nullptr ? body->orbit->mean : g_moon;
        }

        void record_ship(wire::ShipSpawn const* spawn) noexcept
        {
            Ship ship{
                .id       = spawn->id,
                .owner    = spawn->owner,
                .flown    = spawn->flown,
                .mass     = spawn->mass,
                .around   = spawn->around,
                .position = f64vec3{spawn->x, spawn->y, spawn->z},
                .rotation = f64quat{spawn->rotation_w, spawn->rotation_x, spawn->rotation_y, spawn->rotation_z},
                .files    = {},
                .nodes    = {},
                .seat     = spawn->pilot_eye != nullptr,
            };
            for (wire::ShipModel const& model : span{spawn->models, static_cast<size_t>(spawn->model_count)})
            {
                ship.files.emplace_back(model.file, static_cast<size_t>(model.file_length));
                ship.nodes.emplace_back(model.node, static_cast<size_t>(model.node_length));
            }
            g_ships.push_back(std::move(ship));
        }

        // Ground a kilometre up everywhere, and no turn.
        bool flat_ground(wire::GroundPose* pose) noexcept
        {
            pose->y += 1000.0;
            pose->rotation_w = 1.0;
            pose->rotation_x = 0.0;
            pose->rotation_y = 0.0;
            pose->rotation_z = 0.0;
            return true;
        }

        // The pictures of the game that began last.
        vector<string> g_images;

        i32 record_image(char const* file, i32 length) noexcept
        {
            g_images.emplace_back(file, static_cast<size_t>(length));
            return static_cast<i32>(g_images.size()) - 1;
        }

        // The fonts opened since the last game began, from 1, and letters half as
        // wide as their line is high.
        vector<string> g_fonts;

        i32 record_font(char const* file, i32 length) noexcept
        {
            g_fonts.emplace_back(file, static_cast<size_t>(length));
            return static_cast<i32>(g_fonts.size());
        }

        f32 half_step(i32, u32) noexcept
        {
            return 0.5f;
        }

        constexpr wire::EngineApi kRecorder{
            .log       = record,
            .fault     = record_fault,
            .add_star  = record_star,
            .add_body  = record_body,
            .add_ship  = record_ship,
            .on_ground = flat_ground,
            .add_image = record_image,
            .add_font  = record_font,
            .font_step = half_step,
        };

        // Displays at the pilot's seat and one at the copilot's, and the
        // pilot's armrests and both control panels.
        constexpr array<wire::DisplayInfo, 7> kDisplays{{
            {.name = "pilot_mfd_left", .name_length = 14, .width = 486.0f, .height = 512.0f, .scale = 1.0f},
            {.name = "pilot_mfd_centre", .name_length = 16, .width = 768.0f, .height = 512.0f, .scale = 1.0f},
            {.name = "copilot_mfd_left", .name_length = 16, .width = 486.0f, .height = 512.0f, .scale = 1.0f},
            {.name = "pilot_armrest_left", .name_length = 18, .width = 654.0f, .height = 512.0f, .scale = 0.5f},
            {.name = "pilot_control_left", .name_length = 18, .width = 717.0f, .height = 512.0f, .scale = 0.5f},
            {.name = "pilot_control_right", .name_length = 19, .width = 717.0f, .height = 512.0f, .scale = 0.5f},
            {.name = "pilot_armrest_right", .name_length = 19, .width = 654.0f, .height = 512.0f, .scale = 0.5f},
        }};

        constexpr wire::ShipData ship_at(f64 speed)
        {
            return wire::ShipData{.altitude = 0.0, .speed = speed, .vertical_speed = 0.0, .throttle = 0.0,
                                  .engine_g = 0.0, .pitch_rate = 0.0, .yaw_rate = 0.0, .roll_rate = 0.0,
                                  // In low orbit over the equator, whatever `speed` says.
                                  .place_x = 6.771e6, .place_y = 0.0, .place_z = 0.0,
                                  .velocity_x = 0.0, .velocity_y = 0.0, .velocity_z = -7672.6,
                                  .body_radius = 6.371e6, .body_air = 1.0e5, .body_pull = 3.986e14,
                                  .clock = 0.0, .body = 1,
                                  .boost = false, .assist = true};
        }

        // One frame of a ship at `speed`, and what the pages drew.
        struct Frame
        {
            array<wire::DisplayFrame, kDisplays.size()> displays{};
            array<u8, 2>                                domes{};   // the pilot's and the copilot's
            array<f32, 4>                              skin{};    // the hull's quarters, kelvin
            array<f32vec3, 6>                          plumes{};  // the torch's, the candles' and a mod's
            bool                                       drawn = false;

            Frame(ModHost const& host, f64 speed)
            {
                wire::ShipData const ship = ship_at(speed);
                drawn                     = host.draw_client(wire::ClientFrame{
                                        .live          = &ship,
                                        .held          = &ship,
                                        .displays      = displays.data(),
                                        .display_count = static_cast<i32>(displays.size()),
                                        .dome_count    = static_cast<i32>(domes.size()),
                                        .domes_lit     = domes.data(),
                                        .glows         = skin.data(),
                                        .glow_count    = 1,
                                        .move_count    = 0,
                                        .moves         = nullptr,
                                        .plumes        = &plumes[0].x,
                                        .plume_count   = static_cast<i32>(plumes.size()),
                });
            }

            string text(size_t display) const
            {
                wire::DisplayFrame const& frame = displays[display];
                return string{frame.text, static_cast<size_t>(frame.text_length)};
            }
        };

        // The mods the game ships with, or a set of the tests'.
        bool start(ModHost& host, char const* set)
        {
            g_lines.clear();
            g_fault.clear();
            ModPaths paths = ModPaths::beside_executable();
            if (set != nullptr)
            {
                paths.mods = paths.mods.parent_path() / "test-mods" / set;
            }
            return host.start(paths, kRecorder);
        }

        // Some of the engine's actions, and what a frame's input and a step
        // are made from.
        struct Flown
        {
            static constexpr array<string_view, 9> kActions{
                {"attitude", "boost", "next_page_centre", "next_page_left", "next_page_right", "strafe", "thrust",
                 "toggle_flight_assist", "zoom"}};

            array<wire::ActionValue, kActions.size()> values{};
            wire::ShipStep                            ship{};
            u64                                       steps = 0;

            // What they point at, by its place among kDisplays, and press.
            i32     pointed = -1;
            f32vec2 at{0.0f};
            u32     presses = 0;
            f32     scroll  = 0.0f;

            static bool begin(ModHost const& host, string_view scene = "space")
            {
                g_ships.clear();
                g_images.clear();
                g_fonts.clear();
                g_stars  = 0;
                g_bodies = 0;
                array<wire::ActionName, kActions.size()> names{};
                for (size_t index = 0; index < names.size(); ++index)
                {
                    names[index] = {.name        = kActions[index].data(),
                                    .name_length = static_cast<i32>(kActions[index].size())};
                }
                host.set_actions(names);
                return host.start_sim(scene, nullptr) && host.start_client(1, kDisplays);
            }

            wire::ActionValue& action(string_view name)
            {
                return values[static_cast<size_t>(std::ranges::find(kActions, name) - kActions.begin())];
            }

            bool input(ModHost const& host, bool in_seat = true, u32 player = 1) const
            {
                return host.send_input(wire::ClientInput{
                    .actions      = values.data(),
                    .action_count = static_cast<i32>(values.size()),
                    .player       = player,
                    .ship         = 1,
                    .in_seat      = in_seat,
                    .pointed      = pointed,
                    .pointed_x    = at.x,
                    .pointed_y    = at.y,
                    .presses      = presses,
                    .scroll       = scroll,
                });
            }

            // The Vera Rubin's start, as short as it can be: she begins cold and
            // dark. One bank on one bus, and the avionics on that.
            bool avionics(ModHost const& host)
            {
                bool fine = host.turn_knob("battery", "ON") && host.turn_knob("bank_1", "COOL");
                // 13 seconds, for its leads to cool.
                for (int count = 0; count < 13 * 60; ++count)
                {
                    fine = fine && step(host);
                }
                return fine && host.turn_knob("bank_1", "A") && host.turn_knob("avionics_1", "A") && tick(host);
            }

            // The torch's, after that: two more banks on its bus, since it lights
            // on three, and meanwhile 32 seconds of heat for a coolant loop. Then
            // its own switches, and ten seconds for its drivers to warm.
            bool torch(ModHost const& host)
            {
                bool fine = host.turn_knob("bank_2", "COOL") && host.turn_knob("bank_3", "COOL") &&
                            host.turn_knob("loop_1", "HEAT") && run(host, 32 * 60);
                fine = fine && host.turn_knob("bank_2", "A") && host.turn_knob("bank_3", "A") &&
                       host.turn_knob("torch_power", "A") && host.turn_knob("pump_1", "ON") &&
                       host.turn_knob("nozzle_field", "ON") && host.turn_knob("pellet_feed", "ON") &&
                       host.turn_knob("drivers", "WARM") && host.turn_knob("ignite", "ON") &&
                       host.turn_knob("tap", "ON");
                return fine && run(host, 11 * 60);
            }

            bool run(ModHost const& host, int count)
            {
                bool fine = true;
                for (int index = 0; index < count; ++index)
                {
                    fine = fine && step(host);
                }
                return fine;
            }

            // Six steps, one of which is a tick of her systems, for them to see
            // a knob that was turned.
            bool tick(ModHost const& host)
            {
                return run(host, 6);
            }

            // And the displays' own switches.
            bool power(ModHost const& host)
            {
                return host.turn_knob("pilot_mfd_power", "ON") && host.turn_knob("copilot_mfd_power", "ON") &&
                       avionics(host);
            }

            bool step(ModHost const& host)
            {
                ship.ship = 1;
                return host.step_sim(wire::SimStep{
                    .number = steps++, .seconds = 1.0 / 60.0, .clock = 0.0, .ships = &ship, .ship_count = 1});
            }
        };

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
        REQUIRE(start(host, "game"));
        REQUIRE(Flown::begin(host));

        // The guide's gauge puts itself on the pilot's left display; the
        // copilot's has a page of its own.
        Flown flown;
        REQUIRE(flown.power(host));
        Frame const first{host, 12.5};
        REQUIRE(first.drawn);
        CHECK(first.text(0).contains("12.5m/s"));
        CHECK(first.displays[0].command_count > 1);
        CHECK(first.displays[0].commands[0].colour >> 24 == 255);
        CHECK(first.text(2).contains("FLIGHT"));

        // Five presses in one frame, from the gauge: past the lounge's page, the
        // moonlet's and the poster's, round to the first, which is the game's
        // flight page, and on to its orbit page. Not before the step that hears of
        // them, and on that display alone.
        flown.action("next_page_left").fired = 1;
        for (int press = 0; press < 5; ++press)
        {
            REQUIRE(flown.input(host));
        }
        CHECK(Frame{host, 12.5}.text(0).contains("12.5m/s"));
        REQUIRE(flown.step(host));
        Frame const stepped{host, 12.5};
        CHECK(stepped.text(0).contains("STABLE"));
        CHECK(stepped.text(0).contains("PERIOD1:32:"));
        CHECK(stepped.text(2).contains("FLIGHT"));

        // Out of the seat the keys do nothing.
        REQUIRE(flown.input(host, false));
        REQUIRE(flown.step(host));
        CHECK(Frame{host, 12.5}.text(0).contains("STABLE"));

        // By name, whichever seat it is at.
        CHECK(host.show_page("copilot_mfd_left", "gauge:speed"));
        CHECK_FALSE(host.show_page("copilot_mfd_left", "gauge:nothing"));
        CHECK_FALSE(host.show_page("nowhere", "gauge:speed"));
        flown.values = {};
        REQUIRE(flown.step(host));
        CHECK(Frame{host, 99.0}.text(2).contains("99.0"));

        // Another game starts over.
        REQUIRE(Flown::begin(host));
        CHECK_FALSE(Frame{host, 7.0}.displays[0].lit);
        REQUIRE(flown.power(host));
        Frame const again{host, 7.0};
        CHECK(again.text(0).contains("7.0m/s"));
        CHECK(again.text(2).contains("FLIGHT"));
        CHECK(g_fault.empty());
        CHECK(host.shutdown());
    }

    TEST_CASE("the guide's poster has its picture, gradients and a clip that ends", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, "game"));
        REQUIRE(Flown::begin(host));
        // After the game's own.
        REQUIRE(g_images.size() == 2);
        CHECK(std::filesystem::path{g_images[1]}.filename() == "patch.png");
        CHECK(std::filesystem::exists(g_images[1]));

        Flown flown;
        REQUIRE(flown.power(host));
        REQUIRE(host.show_page("pilot_mfd_centre", "poster:welcome"));
        REQUIRE(flown.step(host));
        Frame const frame{host, 0.0};
        CHECK(frame.text(1).contains("Welcome aboard"));

        wire::DisplayFrame const&       drawn = frame.displays[1];
        span<wire::DrawCommand const> const commands{drawn.commands, static_cast<size_t>(drawn.command_count)};
        CHECK(commands[0].kind == wire::DrawKind::Rectangle);
        CHECK(commands[0].colour != commands[0].colour_to);
        CHECK(commands[1].kind == wire::DrawKind::Image);
        CHECK(commands[1].image == 1);
        // As wide as it is high, as the file is.
        CHECK(commands[1].x1 - commands[1].x0 == commands[1].y1 - commands[1].y0);

        // One round the list, and one that takes it away again, before the tabs.
        vector<f32> clips;
        for (wire::DrawCommand const& command : commands)
        {
            if (command.kind == wire::DrawKind::Clip)
            {
                clips.push_back(command.y1);
            }
        }
        REQUIRE(clips.size() == 2);
        CHECK(clips[0] < 460.0f);
        CHECK(clips[1] > 512.0f);

        CHECK(g_fault.empty());
        CHECK(host.shutdown());
    }

    TEST_CASE("the guide's lounge writes in the game's fonts, and its list scrolls", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, "game"));
        REQUIRE(Flown::begin(host));
        // After the one that the game's own page for the commons opens.
        REQUIRE(g_fonts.size() == 3);
        CHECK(std::filesystem::path{g_fonts[1]}.filename() == "Sora-Regular.ttf");
        CHECK(std::filesystem::exists(g_fonts[2]));

        Flown flown;
        REQUIRE(flown.power(host));
        REQUIRE(host.show_page("pilot_mfd_centre", "lounge:wall"));
        REQUIRE(flown.step(host));

        // The first notice, by the font and the height that only its cards' headings have.
        auto const first = [&] {
            Frame const              frame{host, 0.0};
            wire::DisplayFrame const drawn = frame.displays[1];
            for (wire::DrawCommand const& command : span{drawn.commands, static_cast<size_t>(drawn.command_count)})
            {
                if (command.kind == wire::DrawKind::Text && command.font == 3 && command.size == 22.0f)
                {
                    return command.y0;
                }
            }
            return -1.0f;
        };
        f32 const top = first();
        CHECK(top > 0.0f);
        flown.pointed = 1;
        flown.at      = f32vec2{200.0f, 400.0f};
        flown.scroll  = -0.5f;
        REQUIRE(flown.input(host));
        CHECK(first() == top);
        REQUIRE(flown.step(host));
        CHECK(first() == top - 32.0f);

        CHECK(g_fault.empty());
        CHECK(host.shutdown());
    }

    TEST_CASE("the ship starts cold, and touches of her panels light the displays", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, nullptr));
        REQUIRE(Flown::begin(host));

        // Only the armrests' panels have cells of their own.
        Frame const cold{host, 0.0};
        REQUIRE(cold.drawn);
        CHECK_FALSE(cold.displays[1].lit);
        CHECK(cold.displays[1].command_count == 0);
        CHECK(cold.displays[3].lit);
        CHECK(cold.text(3).contains("BATTERY"));
        CHECK(cold.text(3).contains("LEVER"));
        CHECK(cold.displays[6].lit);
        CHECK(cold.text(6).contains("MFD POWER"));
        CHECK(cold.domes == array<u8, 2>{{0, 0}});
        CHECK_FALSE(cold.displays[4].lit);

        // The displays' own switch, on the right of the right armrest's middle
        // row, then the battery's in the left one's upper, which lights the
        // power panel. Pointing alone changes nothing.
        Flown flown;
        flown.pointed = 6;
        flown.at      = f32vec2{490.0f, 116.0f};
        REQUIRE(flown.input(host));
        REQUIRE(flown.step(host));
        flown.presses = 1;
        flown.at.y    = 287.0f;
        REQUIRE(flown.input(host));
        REQUIRE(flown.step(host));
        CHECK_FALSE(Frame{host, 0.0}.displays[1].lit);
        flown.pointed = 3;
        flown.at.y    = 160.0f;
        REQUIRE(flown.input(host));
        CHECK_FALSE(Frame{host, 0.0}.displays[4].lit);
        REQUIRE(flown.step(host));
        CHECK(Frame{host, 0.0}.text(4).contains("AVIONICS"));
        CHECK_FALSE(Frame{host, 0.0}.displays[1].lit);

        // On that: bank 1 to COOL, off the battery, and once its leads are cold
        // on bus A, then the torch and the first avionics.
        auto const press = [&](f32 x, f32 y, int steps) {
            flown.pointed = 4;
            flown.at      = f32vec2{x, y};
            flown.presses = 1;
            bool fine     = flown.input(host) && flown.step(host);
            flown.presses = 0;
            for (int step = 1; step < steps; ++step)
            {
                fine = fine && flown.step(host);
            }
            return fine && Frame{host, 0.0}.drawn;
        };
        // Each for a tick of her systems, six steps, at the least.
        REQUIRE(press(242.0f, 54.0f, 13 * 60));
        REQUIRE(press(304.0f, 54.0f, 6));
        CHECK(Frame{host, 0.0}.text(4).contains("0 OF 2.8 GW"));
        REQUIRE(press(624.0f, 54.0f, 6));
        CHECK(Frame{host, 0.0}.text(4).contains("1 OF 2.8 GW"));

        // Its two buses are checked each on their own: B on top of A, and A off again.
        REQUIRE(press(681.0f, 54.0f, 6));
        CHECK(Frame{host, 0.0}.text(4).contains("1 OF 2.8 GW"));
        REQUIRE(press(624.0f, 54.0f, 6));
        CHECK(Frame{host, 0.0}.text(4).contains("0 OF 2.8 GW"));
        CHECK_FALSE(Frame{host, 0.0}.displays[1].lit);

        // The drives that are still to come turn nothing.
        CHECK(Frame{host, 0.0}.text(4).contains("SLIPSPACE"));
        REQUIRE(press(624.0f, 166.0f, 6));
        CHECK_FALSE(Frame{host, 0.0}.displays[1].lit);
        REQUIRE(press(624.0f, 278.0f, 6));
        flown.presses = 1;
        Frame const lit{host, 0.0};
        CHECK(lit.displays[1].lit);
        CHECK(lit.text(1).contains("PITCH"));
        CHECK(lit.text(1).contains("IDLE"));
        CHECK_FALSE(lit.displays[2].lit);
        CHECK(lit.domes == array<u8, 2>{{0, 0}});

        // The centre display's second tab of four is the orbit page's. The
        // panels' own pages have none.
        flown.pointed = 1;
        flown.at      = f32vec2{288.0f, 490.0f};
        REQUIRE(flown.input(host));
        REQUIRE(flown.step(host));
        CHECK(Frame{host, 0.0}.text(1).contains("STABLE"));
        CHECK_FALSE(lit.text(1).contains("SWITCHES"));

        // A dome of its own for each seat.
        CHECK(host.turn_knob("copilot_dome_power", "ON"));
        REQUIRE(flown.step(host));
        CHECK(Frame{host, 0.0}.domes == array<u8, 2>{{0, 1}});
        CHECK_FALSE(host.turn_knob("battery", "HALF"));
        CHECK_FALSE(host.turn_knob("nothing", "ON"));
        CHECK_FALSE(host.show_page("pilot_mfd_centre", "base:switches"));

        CHECK(g_fault.empty());
        CHECK(host.shutdown());
    }

    TEST_CASE("the guide's knob is turned by a button on its page", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, "game"));
        REQUIRE(Flown::begin(host));
        REQUIRE(host.show_page("pilot_mfd_centre", "dimmer:speed"));
        Flown flown;
        REQUIRE(flown.power(host));

        // The figure is the page's first command.
        auto const alpha = [&] { return Frame{host, 5.0}.displays[1].commands[0].colour >> 24; };
        CHECK(alpha() == 89);

        // The lamp takes a moment: its system sets a gauge that the page reads.
        auto const half_second = [&] {
            bool fine = true;
            for (int count = 0; count < 30; ++count)
            {
                fine = fine && flown.step(host);
            }
            return fine;
        };
        REQUIRE(host.turn_knob("dimmer_speed_light", "OFF"));
        REQUIRE(flown.step(host));
        CHECK(alpha() < 89);
        CHECK(alpha() > 0);
        REQUIRE(half_second());
        CHECK(alpha() == 0);

        flown.pointed = 1;
        flown.at      = f32vec2{384.0f, 360.0f};
        flown.presses = 1;
        REQUIRE(flown.input(host));
        REQUIRE(half_second());
        CHECK(alpha() == 255);

        // And by one on its panel page, which has the fourth tab of the ship's
        // control panel, after the power's, the cooling's and the hull's.
        CHECK(Frame{host, 5.0}.text(4).contains("AVIONICS"));
        flown.pointed = 4;
        flown.at      = f32vec2{600.0f, 490.0f};
        REQUIRE(flown.input(host));
        REQUIRE(flown.step(host));
        CHECK(Frame{host, 5.0}.text(4).contains("LOW"));
        CHECK_FALSE(Frame{host, 5.0}.text(4).contains("AVIONICS"));
        flown.at = f32vec2{100.0f, 200.0f};
        REQUIRE(flown.input(host));
        REQUIRE(half_second());
        CHECK(alpha() == 0);
        CHECK(g_fault.empty());
        CHECK(host.shutdown());
    }

    TEST_CASE("a display that starts with a page no mod has stops the game", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, "page_missing"));
        CHECK_FALSE(Flown::begin(host));
        CAPTURE(g_fault);
        CHECK(g_fault.starts_with("System.IO.InvalidDataException: the display pilot_mfd_left of ship 1 starts with "
                                  "\"forgetful:gone\""));
        CHECK(complained("no mod has such a page"));
        CHECK(host.shutdown());
    }

    TEST_CASE("the game flies its ship from the actions, for whoever is in the seat", "[mods][flight]")
    {
        ModHost host;
        REQUIRE(start(host, nullptr));
        REQUIRE(Flown::begin(host));

        // Cold and dark, the lever does nothing, and she keeps her spin.
        Flown flown;
        flown.action("thrust").x = 1.0f;
        flown.ship.spin_y        = 0.25;
        REQUIRE(flown.input(host));
        REQUIRE(flown.step(host));
        CHECK(flown.ship.acceleration_y == 0.0);
        CHECK(flown.ship.spin_y == 0.25);
        CHECK(flown.ship.throttle == 0.0);
        flown.ship.spin_y = 0.0;
        REQUIRE(flown.input(host, false));
        REQUIRE(flown.avionics(host));

        // Nor does it beside the seat.
        flown.ship.assist = true;
        REQUIRE(flown.input(host, false));
        REQUIRE(flown.step(host));
        CHECK(flown.ship.acceleration_y == 0.0);

        // In it, not without the torch's power, though the lever shows.
        REQUIRE(flown.input(host));
        REQUIRE(flown.step(host));
        CHECK(flown.ship.acceleration_y == 0.0);
        CHECK(flown.ship.throttle == 1.0);
        REQUIRE(flown.input(host, false));
        REQUIRE(flown.torch(host));

        // Then it lights over half a second, and gives the 1 g that AUTO
        // holds, through the steps after.
        REQUIRE(flown.input(host));
        REQUIRE(flown.run(host, 28));
        CHECK(flown.ship.acceleration_y == 0.0);
        REQUIRE(flown.run(host, 4));
        f64 const cruise = flown.ship.acceleration_y;
        CHECK(std::abs(cruise - 9.80665) < 1e-3);
        REQUIRE(flown.step(host));
        CHECK(std::abs(flown.ship.acceleration_y - cruise) < 1e-4);
        CHECK(flown.ship.throttle == 1.0);

        // Its heat goes to the two quarters of the hull that the one loop has.
        for (int step = 0; step < 60; ++step)
        {
            REQUIRE(flown.step(host));
        }
        array<f32, 4> const skin = Frame{host, 0.0}.skin;
        CHECK(skin[0] > 300.0f);
        CHECK(skin[0] == skin[2]);
        CHECK(skin[1] == 291.0f);
        CHECK(skin[1] == skin[3]);

        // Boosted, back on the stick: nose up, which is about the ship's -X.
        flown.action("boost").active = true;
        flown.action("attitude").y   = 1.0f;
        REQUIRE(flown.input(host));
        REQUIRE(flown.step(host));
        CHECK(std::abs(flown.ship.acceleration_y - 1.5 * cruise) < 1e-3);
        CHECK(flown.ship.boost);
        CHECK(flown.ship.spin_x < 0.0);

        // Another player asks for the seat and the controls, and gets neither.
        flown.values = {};
        REQUIRE(flown.input(host, true, 2));
        REQUIRE(flown.step(host));
        CHECK(std::abs(flown.ship.acceleration_y - 1.5 * cruise) < 1e-3);

        // Out of the seat, the controls centre and the assist stops the turn.
        REQUIRE(flown.input(host, false));
        for (int step = 0; step < 10; ++step)
        {
            REQUIRE(flown.step(host));
        }
        CHECK(flown.ship.acceleration_y == 0.0);
        CHECK(flown.ship.spin_x == 0.0);

        // A new game remembers nothing of it.
        flown.action("thrust").x = 1.0f;
        REQUIRE(flown.input(host));
        REQUIRE(Flown::begin(host));
        REQUIRE(flown.avionics(host));
        REQUIRE(flown.torch(host));
        CHECK(flown.ship.acceleration_y == 0.0);
        REQUIRE(flown.input(host));
        REQUIRE(flown.run(host, 32));
        CHECK(std::abs(flown.ship.acceleration_y - cruise) < 1e-4);

        CHECK(g_fault.empty());
        CHECK(host.shutdown());
    }

    TEST_CASE("the game puts its ship in either scene, anew for each game", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, nullptr));
        REQUIRE(Flown::begin(host, "field"));
        CHECK(g_stars + g_bodies == 0);
        REQUIRE(g_ships.size() == 1);
        CHECK_FALSE(g_ships[0].flown);
        CHECK(g_ships[0].position == f64vec3{1.3218, 1000.0 - 0.23, 43.607});

        for (int game = 0; game < 2; ++game)
        {
            REQUIRE(Flown::begin(host));
            CHECK(g_stars == 1);
            CHECK(g_bodies == 2);
            REQUIRE(g_ships.size() == 1);
            Ship const& ship = g_ships[0];
            CHECK(ship.id == 1);
            CHECK(ship.owner == 1);
            CHECK(ship.flown);
            CHECK(ship.seat);
            CHECK(ship.mass == 700'000.0);
            CHECK(ship.nodes == vector<string>{"", "", "", "", "", "", "", "", "", "Seat_Pilot", "Seat_Copilot",
                                               "Seat_Rear_L", "Seat_Rear_R"});
            for (string const& file : ship.files)
            {
                CHECK(std::filesystem::exists(file));
            }

            // 400 km over the Earth, nose 20 degrees down.
            f64vec3 const up = ship.position;
            CHECK(ship.around == 1);
            CHECK(std::abs(glm::length(up) - 6'771'000.0) < 1e-6);
            f64 const climb = glm::dot(ship.rotation * f64vec3{0.0, 1.0, 0.0}, glm::normalize(up));
            CHECK(std::abs(climb + std::sin(glm::radians(20.0))) < 1e-9);
        }

        CHECK_FALSE(Flown::begin(host, "nowhere"));
        CHECK(g_fault.contains("scenes/nowhere.json"));
        CHECK(host.shutdown());
    }

    TEST_CASE("a mod without code adds a ship and changes the game's", "[mods][flight]")
    {
        ModHost host;
        REQUIRE(start(host, "game"));
        CHECK(std::ranges::any_of(g_lines, [](Line const& line) {
            return line.text == "mods: tug patches base:modules/vera_rubin_torch.json: replace /torch/auto_g";
        }));
        REQUIRE(Flown::begin(host));
        REQUIRE(g_ships.size() == 2);
        CHECK(g_ships[1].id == 2);
        CHECK(g_ships[1].owner == 0);
        CHECK(g_ships[1].mass == 275'000.0);
        CHECK(std::abs(glm::length(g_ships[1].position - g_ships[0].position) - 60.0) < 1.0);

        // The player's, with the guide's stronger drive.
        Flown flown;
        REQUIRE(flown.avionics(host));
        REQUIRE(flown.torch(host));
        flown.action("thrust").x = 1.0f;
        REQUIRE(flown.input(host));
        REQUIRE(flown.run(host, 32));
        CHECK(std::abs(flown.ship.acceleration_y - 1.5 * 9.80665) < 1e-3);
        CHECK(host.shutdown());
    }

    TEST_CASE("a mod adds a moon, and its page finds the moons and the way", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, "game"));
        REQUIRE(Flown::begin(host));
        CHECK(g_bodies == 3);
        REQUIRE(host.show_page("copilot_mfd_left", "moonlet:moons"));
        Flown flown;
        REQUIRE(flown.power(host));

        Frame const frame{host, 0.0};
        REQUIRE(frame.drawn);
        string const page = frame.text(2);
        INFO(page);
        CHECK(page.contains("ABOUT EARTH"));
        CHECK(page.contains("STAYS HERE"));
        size_t const moon    = page.find("MOON");
        size_t const moonlet = page.find("MOONLET");
        REQUIRE(moon != string::npos);
        REQUIRE(moonlet != string::npos);
        CHECK(std::abs(std::strtod(page.c_str() + moon + 4, nullptr) - 384'000.0) < 30'000.0);
        CHECK(std::abs(std::strtod(page.c_str() + moonlet + 7, nullptr) - 100'000.0) < 8'000.0);
        CHECK(host.shutdown());
    }

    TEST_CASE("a mod's reactor runs on the ship's ports, and stops for want of cooling", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, "game"));
        REQUIRE(Flown::begin(host));

        // Its page is the third tab of the right panel, after the torch's and the candles'.
        REQUIRE(host.show_page("pilot_control_right", "reactor:reactor"));
        Flown      flown;
        auto const page = [&] { return Frame{host, 0.0}.text(5); };
        REQUIRE(flown.avionics(host));
        CHECK(page().contains("NO BANK ON BUS B"));

        // It does not start without one, nor with its breaker open.
        REQUIRE(host.turn_knob("reactor_run", "ON"));
        REQUIRE(flown.run(host, 60));
        CHECK(page().contains("NO BANK ON BUS B"));
        REQUIRE((host.turn_knob("bank_2", "COOL") && host.turn_knob("loop_1", "HEAT")));
        REQUIRE(flown.run(host, 32 * 60));
        REQUIRE((host.turn_knob("bank_2", "B") && host.turn_knob("pump_1", "ON")));
        REQUIRE(flown.run(host, 60));
        CHECK(page().contains("NO BANK ON BUS B"));

        // Twenty seconds on the banks, and then it carries the ship.
        REQUIRE(host.turn_knob("reactor_breaker", "ON"));
        REQUIRE(flown.run(host, 19 * 60));
        CHECK(page().contains("STARTING"));
        CHECK_FALSE(Frame{host, 0.0}.text(4).contains("NO LIMIT"));
        CHECK_FALSE(Frame{host, 0.0}.text(4).contains("DRAW-"));
        REQUIRE(flown.run(host, 2 * 60));
        CHECK(page().contains("RUNNING"));
        CHECK(Frame{host, 0.0}.plumes[5] == f32vec3{1.0f, 0.0f, 0.0f});
        CHECK(page().contains("2.0 MW"));
        CHECK(Frame{host, 0.0}.text(4).contains("NO LIMIT"));
        // It gives more than she takes.
        CHECK(Frame{host, 0.0}.text(4).contains("DRAW-"));

        // A minute later its heat has all gone.
        REQUIRE(flown.run(host, 60 * 60));
        CHECK(page().contains("RUNNING"));
        CHECK(page().contains("HEAT0%"));

        // Without the pump it has thirty seconds, and then stays off until RESET.
        REQUIRE(host.turn_knob("pump_1", "OFF"));
        REQUIRE(flown.run(host, 28 * 60));
        CHECK(page().contains("RUNNING"));
        REQUIRE(flown.run(host, 4 * 60));
        CHECK(page().contains("OVERHEATED"));
        REQUIRE(host.turn_knob("reactor_run", "ON"));
        REQUIRE(flown.run(host, 60));
        CHECK(page().contains("OVERHEATED"));
        REQUIRE(host.turn_knob("pump_1", "ON"));
        REQUIRE(flown.run(host, 60));
        REQUIRE(host.turn_knob("cooling_reset", "RESET"));
        REQUIRE(flown.tick(host));
        CHECK(page().contains("READY"));
        CHECK(g_fault.empty());
        CHECK(host.shutdown());
    }

    TEST_CASE("a mod's autopilot turns the game's ship, until the pilot moves the stick", "[mods][flight]")
    {
        ModHost host;
        REQUIRE(start(host, "game"));
        for (f64vec3 const velocity : {f64vec3{0.0, 0.0, 100.0}, f64vec3{30.0, -100.0, 20.0}, f64vec3{0.0, -100.0, 0.0}})
        {
            CAPTURE(velocity.x, velocity.y, velocity.z);
            REQUIRE(Flown::begin(host));
            Flown flown;
            flown.ship.velocity_x = velocity.x;
            flown.ship.velocity_y = velocity.y;
            flown.ship.velocity_z = velocity.z;

            // The engine's part: she turns as she was told to.
            f64quat    rotation{1.0, 0.0, 0.0, 0.0};
            auto const run = [&](int count) {
                bool fine = true;
                for (int step = 0; step < count; ++step)
                {
                    flown.ship.rotation_w = rotation.w;
                    flown.ship.rotation_x = rotation.x;
                    flown.ship.rotation_y = rotation.y;
                    flown.ship.rotation_z = rotation.z;
                    fine                  = fine && flown.step(host);
                    f64vec3 const spin{flown.ship.spin_x, flown.ship.spin_y, flown.ship.spin_z};
                    f64 const     angle = glm::length(spin) / 60.0;
                    if (angle > 0.0)
                    {
                        rotation = glm::normalize(rotation * glm::angleAxis(angle, glm::normalize(spin)));
                    }
                }
                return fine;
            };
            auto const off = [&] {
                return 1.0 - glm::dot(rotation * f64vec3{0.0, 1.0, 0.0}, glm::normalize(velocity));
            };

            // Nothing without avionics, and it does not wait for them either.
            REQUIRE(host.turn_knob("prograde_hold", "HOLD"));
            REQUIRE(run(60));
            CHECK(rotation == f64quat{1.0, 0.0, 0.0, 0.0});
            REQUIRE(flown.avionics(host));
            REQUIRE(run(60));
            CHECK(rotation == f64quat{1.0, 0.0, 0.0, 0.0});

            // Half a turn takes her fifteen seconds at the best, and it a few more.
            REQUIRE(flown.input(host));
            REQUIRE(host.turn_knob("prograde_hold", "HOLD"));
            REQUIRE(run(22 * 60));
            CHECK(off() < 1e-5);
            REQUIRE(run(10 * 60));
            CHECK(off() < 1e-8);
            CHECK(std::abs(flown.ship.spin_x) + std::abs(flown.ship.spin_y) + std::abs(flown.ship.spin_z) < 1e-4);

            // The stick takes over, and keeps her when it is let go.
            flown.action("attitude").y = 1.0f;
            REQUIRE(flown.input(host));
            REQUIRE(run(3 * 60));
            flown.values = {};
            REQUIRE(flown.input(host));
            REQUIRE(run(10 * 60));
            CHECK(off() > 0.01);
            CHECK(flown.ship.spin_x == 0.0);
        }
        CHECK(g_fault.empty());
        CHECK(host.shutdown());
    }

    TEST_CASE("a saved game goes on in a new one, other mods' ships and systems and all", "[mods]")
    {
        std::filesystem::path const saves = std::filesystem::temp_directory_path() / "encke-test-sauvées";
        std::filesystem::remove_all(saves);

        ModHost host;
        REQUIRE(start(host, "game"));
        host.set_saves(saves);
        CHECK(host.saves().empty());
        REQUIRE(Flown::begin(host));

        // The reactor is half way through its start, and the autopilot holds.
        Flown      flown;
        auto const page = [&] { return Frame{host, 0.0}.text(5); };
        REQUIRE(host.show_page("pilot_control_right", "reactor:reactor"));
        REQUIRE(flown.power(host));
        REQUIRE(host.show_page("pilot_mfd_centre", "base:orbit"));
        REQUIRE((host.turn_knob("bank_2", "COOL") && host.turn_knob("loop_1", "HEAT")));
        REQUIRE(flown.run(host, 32 * 60));
        REQUIRE((host.turn_knob("bank_2", "B") && host.turn_knob("pump_1", "ON") && host.turn_knob("reactor_run", "ON") &&
                 host.turn_knob("reactor_breaker", "ON") && host.turn_knob("prograde_hold", "HOLD")));
        REQUIRE(flown.run(host, 10 * 60));
        REQUIRE(page().contains("STARTING"));

        // As the engine has the ships: the player's has moved, the tug not.
        array<wire::ShipStep, 2> ships{flown.ship, flown.ship};
        ships[0].around     = 2;
        ships[1].around     = 1;
        ships[0].position_x = 1.0 / 3.0;
        ships[0].velocity_y = 7800.25;
        ships[0].rotation_w = 0.6;
        ships[0].rotation_x = 0.8;
        ships[1].ship       = 2;
        ships[1].position_x = -5.0;
        ships[1].rotation_w = 1.0;
        string const folder = host.new_universe("Première: essai");
        CHECK(folder == "Première_ essai");
        wire::SimStep const now{
            .number = flown.steps, .seconds = 1.0 / 60.0, .clock = 1.0e6, .ships = ships.data(),
            .ship_count = static_cast<i32>(ships.size())};
        f64 const start = g_moon;
        REQUIRE(host.save(now, folder, "Première: essai") == SaveResult::Saved);
        REQUIRE(host.save(now, folder, "Première: essai") == SaveResult::Saved);
        vector<Save> const list = host.saves();
        REQUIRE(list.size() == 2);
        CHECK(list[0].name == "Première: essai");
        CHECK(list[0].folder == folder);
        CHECK(list[1].older == 1);
        CHECK((list[0].problem + list[0].note).empty());
        string const drawn = page();

        // Another game meanwhile, and then the save, once.
        CHECK_FALSE(host.read_save("nowhere", 0));
        REQUIRE(Flown::begin(host));
        CHECK_FALSE(page().contains("STARTING"));
        REQUIRE(host.read_save(folder, 0));
        REQUIRE(Flown::begin(host));
        REQUIRE(g_ships.size() == 2);
        CHECK(g_ships[0].id == 1);
        CHECK(g_ships[0].owner == 1);
        CHECK(g_ships[0].around == 2);
        CHECK(g_ships[1].around == 1);
        // The Moon is where it had got to: 11.57 days of its 27.4 on.
        CHECK(std::abs(g_moon - start - 2.0 * 3.14159265 * 11.574 / 27.45) < 0.01);
        CHECK(g_ships[0].position.x == 1.0 / 3.0);
        CHECK(std::abs(g_ships[0].rotation.x - 0.8) < 1e-15);
        CHECK(g_ships[1].id == 2);
        CHECK(g_ships[1].position.x == -5.0);
        CHECK(g_stars == 1);
        CHECK(g_bodies == 3);

        // All of it before a step, the pages too, and then it goes on.
        CHECK(page() == drawn);
        CHECK(Frame{host, 0.0}.text(1).contains("STABLE"));
        Flown again;
        again.ship.rotation_w = 1.0;
        REQUIRE(again.run(host, 9 * 60));
        CHECK(page().contains("STARTING"));
        REQUIRE(again.run(host, 2 * 60));
        CHECK(page().contains("RUNNING"));

        // A page that is gone leaves the display as it starts.
        std::filesystem::path const file = saves / std::filesystem::path{u8"Première_ essai"} / "universe.json";
        string                      text;
        {
            std::ifstream in{file, std::ios::binary};
            text.assign(std::istreambuf_iterator<char>{in}, {});
        }
        string const orbit = R"("pilot_mfd_centre": "base:orbit")";
        size_t const at    = text.find(orbit);
        REQUIRE(at != string::npos);
        text.replace(at, orbit.size(), R"("pilot_mfd_centre": "gone:drive")");
        std::ofstream{file, std::ios::binary} << text;
        REQUIRE(host.read_save(folder, 0));
        REQUIRE(Flown::begin(host));
        CHECK(said("gone:drive on pilot_mfd_centre of ship 1", wire::LogLevel::Warn));
        CHECK(Frame{host, 0.0}.text(1).contains("PITCH"));

        // The next game is a new one again.
        REQUIRE(Flown::begin(host));
        CHECK(g_ships[0].position.x > 1.0);
        CHECK(host.delete_save(folder));
        CHECK(host.saves().empty());
        CHECK(g_fault.empty());
        CHECK(host.shutdown());
        std::filesystem::remove_all(saves);
    }

    TEST_CASE("the guide's horn rests on through a save", "[mods]")
    {
        std::filesystem::path const saves = std::filesystem::temp_directory_path() / "encke-test-horn";
        std::filesystem::remove_all(saves);
        ModHost host;
        REQUIRE(start(host, "good"));
        host.set_saves(saves);
        REQUIRE(Flown::begin(host));
        auto const sounded = [] {
            return std::ranges::count_if(
                g_lines, [](Line const& line) { return line.text.contains("[horn] player 1 sounds the horn"); });
        };
        Flown flown;
        flown.action("boost").fired = 1;
        REQUIRE(flown.input(host));
        REQUIRE(flown.run(host, 60));
        CHECK(sounded() == 1);
        REQUIRE(host.save(wire::SimStep{.number = flown.steps, .seconds = 1.0 / 60.0, .clock = 0.0, .ships = nullptr,
                                        .ship_count = 0},
                          "one", "one") == SaveResult::Saved);
        REQUIRE(host.read_save("one", 0));
        REQUIRE(Flown::begin(host));
        REQUIRE(flown.input(host));
        REQUIRE(flown.run(host, 62));
        CHECK(sounded() == 1);
        REQUIRE(flown.input(host));
        REQUIRE(flown.step(host));
        CHECK(sounded() == 2);
        CHECK(host.shutdown());
        std::filesystem::remove_all(saves);
    }

    TEST_CASE("a mod's command reaches its simulation half, which may refuse it", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, "good"));
        REQUIRE(Flown::begin(host));

        // The guide's horn, which rests two seconds.
        auto const sounded = [] {
            return std::ranges::count_if(g_lines, [](Line const& line) {
                return line.text.contains("[horn] player 1 sounds the horn of ship 1");
            });
        };
        Flown flown;
        flown.action("boost").fired = 1;
        REQUIRE(flown.input(host));
        CHECK(sounded() == 0);
        REQUIRE(flown.step(host));
        CHECK(sounded() == 1);
        REQUIRE(flown.input(host));
        REQUIRE(flown.step(host));
        CHECK(sounded() == 1);
        for (int step = 0; step < 120; ++step)
        {
            REQUIRE(flown.step(host));
        }
        REQUIRE(flown.input(host));
        REQUIRE(flown.step(host));
        CHECK(sounded() == 2);

        // Nobody flies the ship in this set, so it coasts.
        flown.ship.spin_y = 0.25;
        REQUIRE(flown.step(host));
        CHECK(flown.ship.spin_y == 0.25);
        CHECK(flown.ship.acceleration_y == 0.0);
        CHECK(host.shutdown());
    }

    TEST_CASE("a mod that throws in a step or at a command is named, and moves nothing", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, "step_throws"));
        REQUIRE(Flown::begin(host));
        Flown flown;
        // A quarter turn about X, which takes the bow to +Z.
        flown.ship.rotation_w = std::sqrt(0.5);
        flown.ship.rotation_x = std::sqrt(0.5);
        for (int step = 0; step < 3; ++step)
        {
            // What its controls say, it does within the step.
            REQUIRE(flown.step(host));
            CHECK(std::abs(flown.ship.acceleration_z - 0.25) < 1e-12);
            CHECK(std::abs(flown.ship.acceleration_y) < 1e-12);
        }
        flown.ship = wire::ShipStep{};
        CHECK_FALSE(flown.step(host));
        CHECK(flown.ship.acceleration_y == 0.0);
        CAPTURE(g_fault);
        CHECK(g_fault.starts_with("System.InvalidOperationException: no further"));
        CHECK(g_fault.contains("while stepping the simulation"));
        CHECK(g_fault.contains("mod: stubborn 2.0.0"));
        CHECK(g_fault.contains("simulation step 3"));
        CHECK(g_fault.contains("ship 1: velocity"));

        REQUIRE(Flown::begin(host));
        flown.steps = 5;
        CHECK_FALSE(flown.step(host));
        CHECK(g_fault.starts_with("System.InvalidOperationException: hands off"));
        CHECK(g_fault.contains("while working the ships' controls"));

        REQUIRE(Flown::begin(host));
        flown.steps                 = 0;
        flown.action("boost").fired = 2;
        REQUIRE(flown.input(host));
        CHECK_FALSE(flown.step(host));
        CHECK(g_fault.starts_with("System.InvalidOperationException: player 1 poked it 2 times"));
        CHECK(g_fault.contains("while handling the command stubborn:poke"));
        CHECK(host.shutdown());
    }

    TEST_CASE("a page that throws fails the frame and tells everything it can", "[mods]")
    {
        ModHost host;
        REQUIRE(start(host, "page_throws"));
        REQUIRE(Flown::begin(host));
        CHECK(Frame{host, 50.0}.drawn);
        CHECK(g_fault.empty());

        CHECK_FALSE(Frame{host, 150.0}.drawn);
        CAPTURE(g_fault);
        CHECK(g_fault.starts_with("System.InvalidOperationException: too fast"));
        CHECK(g_fault.contains("while drawing the page brittle:speed on pilot_mfd_centre"));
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
