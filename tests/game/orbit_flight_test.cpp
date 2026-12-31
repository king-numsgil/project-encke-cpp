#include "core/pch.hpp"

#include "game/played_game.hpp"

#include "physics/ship_flight.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>

// The whole game going round the Earth, by the numbers.
namespace encke
{
    using Catch::Matchers::WithinAbs;
    using Catch::Matchers::WithinRel;

    namespace
    {
        constexpr f64 kPi = 3.14159265358979323846;

        // Which way she points, in the world.
        f64vec3 nose(PlayedGame& play)
        {
            Scene const& scene = play.game().scene;
            return scene.registry.get<WorldTransform>(scene.ship).rotation * f64vec3{0.0, 1.0, 0.0};
        }

        f64 degrees_between(f64vec3 const& a, f64vec3 const& b)
        {
            return glm::degrees(std::acos(glm::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0, 1.0)));
        }

        // Half round, nose up: the stick for a quarter of it and none for the
        // other, by her half_turn_seconds in mods/base/modules/vera_rubin_rcs.json.
        void turn_about(PlayedGame& play)
        {
            f64vec3 const before = nose(play);
            play.hold("attitude", f32vec3{0.0f, 1.0f, 0.0f});
            play.seconds(7.5);
            play.let_go("attitude");
            play.seconds(7.7);
            CHECK(degrees_between(before, nose(play)) > 175.0);
            CHECK_THAT(glm::length(play.flight().rates), WithinAbs(0.0, 0.01));
        }

        // Burns until `reached`, and checks that her orbit took exactly what
        // the engines gave: the work done on her is what its energy changed by.
        void burn(PlayedGame& play, function<bool()> const& reached, f64 limit)
        {
            Scene const&      scene  = play.game().scene;
            f64 const         before = play.path().energy;
            f64               work   = 0.0;
            optional<f64vec3> last;   // none before the first step

            play.hold("thrust", f32vec3{1.0f, 0.0f, 0.0f});
            play.until(
                [&] {
                    auto const& flight = scene.registry.get<physics::ShipFlight>(scene.ship);
                    if (last.has_value())
                    {
                        // What the engines gave in the step from `last` to now.
                        f64vec3 const push =
                            scene.registry.get<WorldTransform>(scene.ship).rotation * flight.acceleration;
                        work += glm::dot(push, 0.5 * (*last + flight.velocity)) / 60.0;
                    }
                    last = flight.velocity;
                    return reached();
                },
                limit);
            play.let_go("thrust");
            CHECK_THAT(play.path().energy - before, WithinRel(work, 1e-3));

            // For the numbers that are held to be read.
            play.seconds(0.5);
        }
    }

    TEST_CASE("the game's ship goes round the Earth without her engines", "[game][orbit]")
    {
        PlayedGame play;

        play.seconds(1.0);
        instruments::FlightData const before = play.flight();
        CHECK_THAT(before.altitude, WithinAbs(400'000.0, 50.0));
        CHECK_THAT(before.speed, WithinAbs(7672.6, 1.0));

        play.seconds(60.0);
        instruments::FlightData const after = play.flight();
        CHECK_THAT(after.altitude, WithinAbs(before.altitude, 5.0));
        CHECK_THAT(after.speed, WithinAbs(before.speed, 0.01));

        // As far round as Kepler has it.
        f64 const distance = glm::length(before.place);
        f64 const period   = 2.0 * kPi * std::sqrt(distance * distance * distance / before.body_pull);
        CHECK_THAT(degrees_between(before.place, after.place), WithinAbs(360.0 * 60.0 / period, 1e-3));

        // Which she keeps pointing through.
        CHECK_THAT(glm::length(after.rates), WithinAbs(0.0, 1e-3));
    }

    TEST_CASE("burns take her down into the air, to the ground, and away for good", "[game][orbit]")
    {
        PlayedGame play;
        play.power();
        play.torch(true);

        instruments::FlightData const start = play.flight();
        f64 const                     air   = start.body_radius + start.body_air;
        CHECK(play.says("pilot_mfd_right", "STABLE"));
        CHECK(play.path().eccentricity < 1e-3);

        // Against her way, her far end stays up where she burns.
        turn_about(play);
        CHECK(degrees_between(nose(play), -play.flight().velocity) < 30.0);
        burn(play, [&] { return play.path().lowest < air; }, 60.0);
        CHECK(play.says("pilot_mfd_right", "IN AIR"));
        burn(play, [&] { return play.path().lowest < start.body_radius; }, 60.0);
        CHECK(play.says("pilot_mfd_right", "IMPACT"));

        // With it, boosted and on all the neon it takes.
        turn_about(play);
        play.turn("doping_ratio", "800");
        play.turn("doping", "MANUAL");
        play.hold("boost");
        burn(play, [&] { return play.path().lowest > air; }, 120.0);
        CHECK(play.says("pilot_mfd_right", "STABLE"));
        burn(play, [&] { return play.path().energy > 0.0; }, 120.0);
        CHECK(play.says("pilot_mfd_right", "ESCAPE"));
        CHECK(play.path().highest == std::numeric_limits<f64>::infinity());
    }

    TEST_CASE("the same flight twice is the same to the last bit", "[game][orbit]")
    {
        auto const fly = [] {
            PlayedGame play;
            play.turn("battery", "ON");
            play.turn("bank_1", "COOL");
            play.seconds(13.0);
            play.turn("bank_1", "A");
            play.turn("avionics_1", "A");
            play.hold("attitude", f32vec3{0.3f, 1.0f, -0.2f});
            play.seconds(3.0);
            play.let_go("attitude");
            play.hold("strafe", f32vec3{1.0f, 0.5f, 0.0f});
            play.seconds(3.0);
            return play.flight();
        };
        instruments::FlightData const first  = fly();
        instruments::FlightData const second = fly();
        CHECK(glm::length(first.rates) < 1.0);
        CHECK(first == second);
    }
}
