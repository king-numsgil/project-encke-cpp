#include "core/pch.hpp"

#include "game/played_game.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

// The whole game from the Earth's sphere of influence into the Moon's.
namespace encke
{
    using Catch::Matchers::WithinAbs;
    using Catch::Matchers::WithinRel;

    namespace
    {
        // The space scenes' stars and bodies, in the order they come.
        constexpr i32 kEarth = 1;
        constexpr i32 kMoon  = 2;

        // What a display says after a label, up to a unit.
        f64 number_after(string const& text, string_view label)
        {
            size_t const at = text.find(label);
            INFO(text);
            REQUIRE(at != string::npos);
            return std::strtod(text.c_str() + at + label.size(), nullptr);
        }

        // The Moon from the ship, as it is drawn.
        f64vec3 moon_from_ship(PlayedGame& play)
        {
            entt::registry const& registry = play.game().scene.registry;
            for (auto const [entity, primary, world] : registry.view<Primary const, WorldTransform const>().each())
            {
                if (primary.index == kMoon)
                {
                    return world.position;
                }
            }
            FAIL("there is no Moon");
            return {};
        }
    }

    TEST_CASE("the ship goes by the Moon's numbers once she is in its sphere", "[game][orbit][moon]")
    {
        // She gets there 20 seconds on, which is before her displays have power.
        PlayedGame play{"space_moon_edge"};
        play.power();
        CHECK(play.flight().body == kMoon);
        CHECK(play.says("pilot_mfd_right", "MOON ORBIT"));
        CHECK(play.says("pilot_mfd_right", "EARTH IN"));

        // Past it at 940 m/s and more, and never to stay.
        Path const path = play.path();
        CHECK(path.energy > 0.0);
        CHECK(play.says("pilot_mfd_right", "ESCAPE"));

        // As low as her way in makes it: a kilometre a second down and 180 m/s across, from
        // the sphere's edge.
        f64 const pull = play.flight().body_pull;
        f64 const edge = 66'196'328.0;
        f64 const spin = 180.0 * edge;
        f64 const work = 0.5 * (1000.0 * 1000.0 + 180.0 * 180.0) - pull / edge;
        CHECK_THAT(path.lowest, WithinRel(spin * spin / pull / (1.0 + std::sqrt(1.0 + 2.0 * work * spin * spin / (pull * pull))),
                                          0.01));
        play.seconds(30.0);
        CHECK_THAT(play.path().energy, WithinRel(path.energy, 1e-9));
        CHECK_THAT(play.path().lowest, WithinAbs(path.lowest, 1.0));
    }

    TEST_CASE("nothing jumps as the ship crosses over to the Moon", "[game][orbit][moon]")
    {
        PlayedGame play{"space_moon_edge"};
        play.seconds(1.0);
        instruments::FlightData before = play.flight();
        CHECK(before.body == kEarth);

        f64vec3 moon    = moon_from_ship(play);
        bool    crossed = false;
        f64     taken   = 1.0;
        for (u32 frame = 0; frame < 25 * 60; ++frame)
        {
            play.frames(1);
            f64vec3 const now = moon_from_ship(play);
            REQUIRE_THAT(glm::length(now - moon) * 60.0, WithinAbs(1016.1, 1.0));
            moon = now;
            taken += crossed ? 0.0 : 1.0 / 60.0;

            instruments::FlightData const after = play.flight();
            if (after.body != before.body)
            {
                crossed = true;
                CHECK(after.body == kMoon);
                CHECK_THAT(after.speed, WithinAbs(1016.1, 1.0));
                CHECK_THAT(after.altitude, WithinAbs(66'196'328.0 - 1'737'400.0, 100.0));
                CHECK_THAT(after.vertical, WithinAbs(-1000.0, 1.0));
            }
            before = after;
        }
        CHECK(crossed);
        CHECK_THAT(taken, WithinAbs(20.0, 0.2));
    }

    TEST_CASE("the way to the Moon is foretold from low orbit, and kept through a save", "[game][orbit][moon]")
    {
        PlayedGame play{"space_to_moon"};
        play.power();
        CHECK(play.says("pilot_mfd_right", "EARTH ORBIT"));
        string const page = play.text("pilot_mfd_right");
        CAPTURE(page, play.path().highest, play.path().lowest, play.flight().clock, play.flight().speed);
        CHECK(page.contains("MOON IN"));
        CHECK(page.contains("3 d 12 h"));
        f64 const pass = number_after(page, "PASS AT");
        CHECK_THAT(pass, WithinAbs(1037.0, 15.0));

        // Loaded, the Moon is where it had got to, and so is she.
        f64vec3 const moon = moon_from_ship(play);
        play.save();
        play.load();
        CHECK_THAT(glm::length(moon_from_ship(play) - moon), WithinAbs(0.0, 1e-3));
        play.seconds(0.5);
        CHECK_THAT(number_after(play.text("pilot_mfd_right"), "PASS AT"), WithinAbs(pass, 2.0));
    }

    TEST_CASE("the ship goes round the Moon", "[game][orbit][moon]")
    {
        PlayedGame play{"space_moon"};
        play.seconds(60.0);
        CHECK(play.flight().body == kMoon);
        CHECK_THAT(play.flight().altitude, WithinAbs(100'000.0, 50.0));
        CHECK_THAT(play.flight().speed, WithinAbs(1634.0, 2.0));
        CHECK(play.path().eccentricity < 1e-3);
    }
}
