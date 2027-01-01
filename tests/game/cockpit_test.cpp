#include "core/pch.hpp"

#include "game/played_game.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

// The cockpit worked by hand: the pilot looks at a switch and presses it, so a
// panel that has moved, or a button on it, fails here. How the pages look is
// the scenarios' to show, and what the systems do by themselves is in
// managed/Tests.
//
// The angles are degrees left and up of straight ahead.
namespace encke
{
    using Catch::Matchers::WithinAbs;

    TEST_CASE("the armrests' switches light the cockpit, and a tab turns a page", "[game][cockpit]")
    {
        PlayedGame play;
        play.frames(6);
        CHECK(play.text("pilot_mfd_centre").empty());
        CHECK(play.text("pilot_control_left").empty());

        // The battery, which lights the control panel over it.
        play.touch(40.9, -52.4);
        CHECK(play.says("pilot_control_left", "SOURCES"));

        // The displays' own switch waits for the avionics.
        play.touch(-45.0, -51.5);
        CHECK(play.text("pilot_mfd_centre").empty());
        play.turn("bank_1", "COOL");
        play.seconds(13.0);
        play.turn("bank_1", "A");
        play.turn("avionics_1", "A");
        CHECK(play.says("pilot_mfd_centre", "FLIGHT"));

        // The centre display's second tab.
        play.touch(3.0, -32.9);
        CHECK(play.says("pilot_mfd_centre", "PERIOD"));
    }

    TEST_CASE("a page that lays itself out is worked by the wheel and by hand, and saved as it stands", "[game][cockpit][saves]")
    {
        // The guide's lounge, whose list has more in it than the display shows.
        PlayedGame            play{nullopt, true};
        constexpr string_view kDisplay = "pilot_mfd_centre";
        play.power();
        play.show(kDisplay, "lounge:wall");
        CHECK(play.says(kDisplay, "Galley"));
        CHECK_FALSE(play.says(kDisplay, "Observatory"));

        // Only the list takes the wheel.
        string const top = play.text(kDisplay);
        play.scroll(0.0, -15.0, -20.0f);
        CHECK(play.says(kDisplay, "Galley"));
        play.scroll(3.0, -30.0, -20.0f);
        CHECK(play.says(kDisplay, "Observatory"));
        CHECK_FALSE(play.says(kDisplay, "Galley"));

        // It is part of the ship, and there again after another page and a save.
        play.show(kDisplay, "base:flight");
        play.show(kDisplay, "lounge:wall");
        CHECK(play.says(kDisplay, "Observatory"));
        play.save();
        play.scroll(3.0, -30.0, 20.0f);
        CHECK(play.says(kDisplay, "Galley"));
        play.load();
        play.frames(3);
        CHECK(play.says(kDisplay, "Observatory"));
        CHECK_FALSE(play.says(kDisplay, "Galley"));
    }

    TEST_CASE("the commons' wall wakes with the battery, and its stars move", "[game][commons]")
    {
        PlayedGame            play;
        constexpr string_view kWall = "commons_wall";
        play.frames(6);
        CHECK(play.text(kWall).empty());
        play.turn("battery", "ON");
        CHECK(play.text(kWall) == "Vera Rubin");

        // No tabs, so nothing else is written on it, and no display in the cockpit
        // has a tab for it.
        CHECK_FALSE(play.says("pilot_control_left", "COMMONS"));

        auto const stars = [&] {
            auto const& displays = play.game().scene.displays;
            auto const  found    = std::ranges::find(displays, kWall, &Scene::Display::name);
            REQUIRE(found != displays.end());
            mods::wire::DisplayFrame const& frame =
                play.game().pages.frames()[static_cast<size_t>(found - displays.begin())];
            vector<f32> places;
            for (mods::wire::DrawCommand const& command :
                 span{frame.commands, static_cast<size_t>(frame.command_count)})
            {
                places.push_back(command.x0);
            }
            return places;
        };
        vector<f32> const before = stars();
        play.seconds(1.0);
        CHECK(stars().size() == before.size());
        CHECK(stars() != before);
    }

    TEST_CASE("the power is started from its panel", "[game][cockpit]")
    {
        PlayedGame            play;
        constexpr string_view kPanel = "pilot_control_left";
        play.turn("battery", "ON");

        // Bank 1 straight to bus A, and RESET.
        play.touch(49.7, -22.4);
        CHECK(play.says(kPanel, "HOT LEADS"));
        play.touch(38.6, -32.2);
        CHECK_FALSE(play.says(kPanel, "HOT LEADS"));

        // More banks at COOL than the battery is good for.
        play.turn("bank_2", "COOL");
        play.turn("bank_3", "COOL");
        play.turn("bank_4", "COOL");
        CHECK(play.says(kPanel, "OVERLOAD"));
        play.touch(38.6, -32.2);
        CHECK_FALSE(play.says(kPanel, "OVERLOAD"));

        // One alone, until its leads are cold; then bus A, avionics, and the
        // torch, for which one bank is not enough.
        play.touch(51.7, -22.4);
        play.seconds(13.0);
        play.touch(49.7, -22.4);
        play.touch(39.3, -28.4);
        CHECK(play.says(kPanel, "0 OF 2.8 GW"));
        play.touch(39.8, -22.1);
        CHECK(play.says(kPanel, "1 OF 2.8 GW"));
        play.turn("pilot_mfd_power", "ON");
        CHECK(play.says("pilot_mfd_centre", "FLIGHT"));

        // Three more, two of them on bus B, which counts for the torch once it
        // is on both.
        play.turn("bank_2", "COOL");
        play.turn("bank_3", "COOL");
        play.turn("bank_4", "COOL");
        play.seconds(13.0);
        play.turn("bank_2", "A");
        play.turn("bank_3", "B");
        play.turn("bank_4", "B");
        CHECK(play.says(kPanel, "2 OF 2.8 GW"));
        play.touch(38.0, -22.0);
        CHECK(play.says(kPanel, "4 OF 2.8 GW"));
    }

    TEST_CASE("the torch is started from its panel, and wrecked with an override", "[game][cockpit]")
    {
        PlayedGame            play;
        constexpr string_view kPanel = "pilot_control_right";
        play.power();
        play.turn("loop_1", "HEAT");
        play.turn("loop_2", "HEAT");
        play.seconds(32.0);
        for (string_view const pump : {"pump_1", "pump_2", "pump_3", "pump_4"})
        {
            play.turn(pump, "ON");
        }
        play.turn("torch_power", "A");
        CHECK(play.says(kPanel, "NO FIELD"));

        // The field, the feed and the drivers; then armed, and the tap.
        play.touch(-39.7, -22.2);
        play.touch(-43.6, -22.2);
        play.touch(-47.4, -22.4);
        // Both the field and the drivers on their way.
        CHECK(play.says(kPanel, "%"));
        play.seconds(11.0);
        CHECK(play.says(kPanel, "NOT ARMED"));
        play.touch(-51.3, -22.5);
        play.touch(-56.0, -22.1);
        CHECK_FALSE(play.says(kPanel, "NOT ARMED"));
        CHECK(play.says("pilot_mfd_centre", "IDLE"));

        play.hold("thrust", f32vec3{1.0f, 0.0f, 0.0f});
        play.seconds(1.0);
        CHECK(play.says(kPanel, "BURNING"));
        CHECK(play.says("pilot_mfd_centre", "TORCH"));
        f64 const cruise = play.flight().engines;
        CHECK(cruise > 0.5);
        play.hold("boost");
        play.seconds(0.5);
        CHECK(play.says("pilot_mfd_centre", "BOOST"));
        CHECK(play.flight().engines > cruise);
        play.let_go("boost");

        // MANUAL, and + three times: more neon is more thrust.
        play.seconds(0.5);
        f64 const lean = play.flight().engines;
        play.touch(-44.7, -27.7);
        play.touch(-52.6, -27.7);
        play.touch(-52.6, -27.7);
        play.touch(-52.6, -27.7);
        play.seconds(0.5);
        CHECK(play.says(kPanel, "150:1"));
        CHECK(play.flight().engines > lean);

        // Without a field it is refused; with the override it burns, once.
        play.let_go("thrust");
        play.turn("nozzle_field", "OFF");
        play.seconds(1.5);
        play.turn("field_override", "OPEN");
        play.hold("thrust", f32vec3{0.5f, 0.0f, 0.0f});
        play.seconds(1.0);
        CHECK(play.says(kPanel, "NO FIELD"));
        CHECK_THAT(play.flight().engines, WithinAbs(0.0, 1e-9));
        play.turn("field_override", "OVERRIDE");
        play.seconds(1.0);
        CHECK(play.says(kPanel, "BELL GONE"));
        CHECK(play.says("pilot_mfd_centre", "BELL GONE"));
    }

    TEST_CASE("the candles are started from their panel, and answer the lever in pairs", "[game][cockpit]")
    {
        PlayedGame            play;
        constexpr string_view kPanel = "pilot_control_right";

        // All they need, on bus B alone.
        play.turn("battery", "ON");
        for (string_view const bank : {"bank_2", "bank_4"})
        {
            play.turn(bank, "COOL");
            play.seconds(13.0);
            play.turn(bank, "B");
        }
        play.turn("avionics_2", "B");
        play.turn("candle_power", "B");
        play.turn("pilot_mfd_power", "ON");

        // The panel's other tab, the magnets, and A to HEAT behind shut doors.
        // LIGHT is too soon, and goes back to that.
        play.touch(-49.4, -34.5);
        CHECK(play.says(kPanel, "NO MAGNETS"));
        play.touch(-51.5, -22.4);
        play.seconds(4.0);
        CHECK_FALSE(play.says(kPanel, "NO MAGNETS"));
        play.touch(-42.3, -26.3);
        CHECK(play.says(kPanel, "HEATING"));
        play.touch(-44.7, -26.3);
        CHECK(play.says(kPanel, "HEATING"));
        for (string_view const candle : {"candle_b", "candle_c", "candle_d"})
        {
            play.turn(candle, "HEAT");
        }
        play.seconds(10.5);
        CHECK(play.says(kPanel, "DOORS"));

        // The doors and the neon, and all four.
        play.touch(-39.6, -22.1);
        play.touch(-45.6, -22.2);
        play.seconds(7.0);
        CHECK(play.says(kPanel, "CAN LIGHT"));
        play.touch(-44.7, -26.3);
        for (string_view const candle : {"candle_b", "candle_c", "candle_d"})
        {
            play.turn(candle, "LIGHT");
        }
        play.seconds(0.5);
        CHECK(play.says(kPanel, "LIT"));
        CHECK_FALSE(play.says(kPanel, "CAN LIGHT"));

        // The lever handed over on the armrest beside it.
        play.touch(43.3, -53.6);
        play.hold("thrust", f32vec3{1.0f, 0.0f, 0.0f});
        play.seconds(4.0);
        CHECK(play.says("pilot_mfd_centre", "CANDLES"));
        f64 const four = play.flight().engines;
        CHECK(four > 0.1);

        // One lost, and the one across from it no longer pushes either.
        play.turn("candle_b", "OFF");
        play.seconds(2.0);
        CHECK(play.says(kPanel, "NEEDS B"));
        CHECK(play.flight().engines < 0.6 * four);
        CHECK(play.flight().engines > 0.4 * four);
    }

    TEST_CASE("her legs, fins and seat move by their switches, and what is touched goes along", "[game][cockpit]")
    {
        PlayedGame play;
        play.turn("battery", "ON");
        play.turn("bank_1", "COOL");
        play.seconds(13.0);
        play.turn("bank_1", "A");
        play.turn("avionics_1", "A");

        // A part of hers, by its place among the moves of her file, in her frame.
        auto const part = [&](u32 index) {
            Scene& scene = play.game().scene;
            for (auto const [entity, moving] : scene.registry.view<MovingPart const>().each())
            {
                if (moving.index == index)
                {
                    return scene.in_ship(entity).position;
                }
            }
            return f64vec3{0.0};
        };
        // The struts are first, four outer and four inner, then the feet.
        f64vec3 const strut = part(4);
        f64vec3 const foot  = part(8);

        // The third tab of the left control panel.
        constexpr string_view kPanel = "pilot_control_left";
        play.show(kPanel, "base:hull_panel");
        CHECK(play.says(kPanel, "STOWED"));
        play.turn("legs", "OUT");
        CHECK(play.says(kPanel, "MOVING"));
        play.seconds(8.5);
        CHECK_FALSE(play.says(kPanel, "MOVING"));
        CHECK_THAT(glm::distance(part(4), strut), WithinAbs(4.07, 1e-4));
        CHECK_THAT(glm::distance(part(8), foot), WithinAbs(4.07, 1e-4));

        // Back, the eyes go with the dome, and the same switch is under the same look.
        f64vec3 const eye = play.game().scene.pilot_eye.position;
        play.touch(-46.7, -52.3);
        play.seconds(4.5);
        f64vec3 const back = play.game().scene.pilot_eye.position;
        CHECK(glm::distance(back, eye) > 0.5);
        CHECK(back.z < eye.z);
        CHECK(play.text("pilot_mfd_centre").empty());
        play.touch(-45.0, -51.5);
        CHECK(play.says("pilot_mfd_centre", "FLIGHT"));

        // A save has it all where it was.
        play.save();
        play.load();
        play.frames(3);
        CHECK(glm::distance(play.game().scene.pilot_eye.position, back) < 1e-6);
        CHECK_THAT(glm::distance(part(4), strut), WithinAbs(4.07, 1e-4));
    }

    TEST_CASE("the torch's plume and its light follow the lever", "[game][cockpit]")
    {
        PlayedGame play;
        play.power();
        play.torch(true);

        // The torch's is the first, before the candles'.
        auto const burning = [&] {
            for (auto const [entity, plume, light] : play.game().scene.registry.view<Plume const, Light const>().each())
            {
                if (plume.index == 0)
                {
                    return f32vec2{plume.strength, light.intensity};
                }
            }
            return f32vec2{-1.0f};
        };
        CHECK(burning() == f32vec2{0.0f});
        play.hold("thrust", f32vec3{0.5f, 0.0f, 0.0f});
        play.seconds(1.0);
        f32vec2 const half = burning();
        CHECK(half.x == 0.5f);
        CHECK(half.y > 0.0f);
        play.hold("thrust", f32vec3{1.0f, 0.0f, 0.0f});
        play.seconds(0.2);
        CHECK(burning() == 2.0f * half);
        play.let_go("thrust");
        play.seconds(0.2);
        CHECK(burning() == f32vec2{0.0f});
    }

    TEST_CASE("the hull glows with the torch's heat, and half of it goes dark with a loop", "[game][cockpit]")
    {
        PlayedGame play;
        play.power();
        play.torch(true);

        play.hold("boost");
        play.hold("thrust", f32vec3{1.0f, 0.0f, 0.0f});
        play.seconds(120.0);
        f64vec2 const boosted = play.hull_kelvin();
        CHECK(boosted.x > 1000.0);
        CHECK_THAT(boosted.y, WithinAbs(boosted.x, 1.0));

        play.turn("pump_1", "OFF");
        play.turn("pump_2", "OFF");
        play.let_go("boost");
        play.hold("thrust", f32vec3{0.5f, 0.0f, 0.0f});
        play.seconds(90.0);
        CHECK(play.says("pilot_mfd_centre", "TORCH"));
        f64vec2 const half = play.hull_kelvin();
        CHECK(half.x > 1000.0);
        CHECK(half.y < 0.8 * half.x);
    }

    TEST_CASE("a saved game goes on as the one it was saved from", "[game][cockpit][saves]")
    {
        PlayedGame play;
        play.power();
        play.torch(false);

        auto const all = [&] {
            vector<string> texts;
            for (Scene::Display const& display : play.game().scene.displays)
            {
                texts.push_back(display.name + ": " + play.text(display.name));
            }
            return texts;
        };

        // Three seconds from the save, twice over.
        play.save();
        play.seconds(3.0);
        instruments::FlightData const first = play.flight();
        vector<string> const          said  = all();
        play.load();
        play.seconds(3.0);
        CHECK(all() == said);
        CHECK_THAT(glm::length(play.flight().place - first.place), WithinAbs(0.0, 1e-3));
        CHECK_THAT(glm::length(play.flight().velocity - first.velocity), WithinAbs(0.0, 1e-6));

        // The switches are as they were, so the lever is all it takes.
        play.hold("thrust", f32vec3{1.0f, 0.0f, 0.0f});
        play.seconds(2.0);
        CHECK(play.says("pilot_control_right", "BURNING"));

        // Saved while it burns, it is loaded out, and does not light by itself
        // however the lever stands.
        play.save();
        play.load();
        play.seconds(2.0);
        CHECK(play.says("pilot_control_right", "LEVER TO 0"));
        play.let_go("thrust");
        play.seconds(0.5);
        play.hold("thrust", f32vec3{1.0f, 0.0f, 0.0f});
        play.seconds(2.0);
        CHECK(play.says("pilot_control_right", "BURNING"));
    }
}
