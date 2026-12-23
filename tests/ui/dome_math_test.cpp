#include "core/pch.hpp"

#include "ui/instruments/dome_math.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace encke::instruments
{
    namespace
    {
        // The torchship's.
        ViewScreen const kDomeScreen{.azimuth        = glm::radians(60.0),
                                     .elevation_low  = glm::radians(-15.0),
                                     .elevation_high = glm::radians(45.0)};
        constexpr f64 kMargin = 0.07;

        bool near(f64 a, f64 b)
        {
            return std::abs(a - b) < 1e-6;
        }

        // `right` and `up` of ahead, degrees, in the sensor's frame.
        f64vec3 toward(f64 right, f64 up)
        {
            f64 const az = -glm::radians(right);
            f64 const el = glm::radians(up);
            return f64vec3{std::sin(az) * std::cos(el), std::sin(el), std::cos(az) * std::cos(el)};
        }
    }

    TEST_CASE("star angles grow turning right, from the world's +X", "[instruments]")
    {
        CHECK(near(star_angles(f64vec3{1.0, 0.0, 0.0}).heading, 0.0));
        // With north up, +Z is to the right of +X.
        CHECK(near(star_angles(f64vec3{0.0, 0.0, 1.0}).heading, glm::radians(90.0)));
        CHECK(near(star_angles(f64vec3{0.0, 0.0, -1.0}).heading, glm::radians(270.0)));
        CHECK(near(star_angles(glm::normalize(f64vec3{1.0, 1.0, 0.0})).elevation, glm::radians(45.0)));
        CHECK(near(star_angles(f64vec3{0.0, 1.0, 0.0}).elevation, glm::radians(90.0)));
        CHECK(star_angles(f64vec3{0.0, 1.0, 0.0}).heading == 0.0);
    }

    TEST_CASE("an arrow only while its marker is off the dome", "[instruments]")
    {
        CHECK_FALSE(edge_arrow(toward(0.0, 0.0), kDomeScreen, kMargin).has_value());
        // In the margin, the dome still shows it.
        CHECK_FALSE(edge_arrow(toward(59.0, 0.0), kDomeScreen, kMargin).has_value());
        CHECK_FALSE(edge_arrow(toward(0.0, -14.5), kDomeScreen, kMargin).has_value());
        CHECK(edge_arrow(toward(61.0, 0.0), kDomeScreen, kMargin).has_value());
        CHECK(edge_arrow(toward(0.0, -16.0), kDomeScreen, kMargin).has_value());
    }

    TEST_CASE("the arrow stands at the rim and points the way to turn", "[instruments]")
    {
        optional<EdgeArrow> const right = edge_arrow(toward(90.0, 0.0), kDomeScreen, kMargin);
        REQUIRE(right.has_value());
        CHECK(near(right->at.x, kDomeScreen.azimuth - kMargin));
        CHECK(near(right->at.y, 0.0));
        CHECK(right->toward.x > 0.999);
        CHECK(near(right->angle, glm::radians(90.0)));

        optional<EdgeArrow> const below = edge_arrow(toward(0.0, -40.0), kDomeScreen, kMargin);
        REQUIRE(below.has_value());
        CHECK(near(below->at.y, kDomeScreen.elevation_low + kMargin));
        CHECK(below->toward.y < -0.999);

        // Behind, up and to the left: the short way round goes up and left.
        optional<EdgeArrow> const behind = edge_arrow(toward(-150.0, 30.0), kDomeScreen, kMargin);
        REQUIRE(behind.has_value());
        CHECK(behind->at.x < 0.0);
        CHECK(behind->at.y > 0.0);
        CHECK(behind->toward.x < 0.0);
        CHECK(behind->angle > glm::radians(90.0));

        optional<EdgeArrow> const astern = edge_arrow(f64vec3{0.0, 0.0, -1.0}, kDomeScreen, kMargin);
        REQUIRE(astern.has_value());
        CHECK(near(astern->at.x, 0.0));
        CHECK(near(astern->at.y, kDomeScreen.elevation_high - kMargin));
        CHECK(astern->toward.y > 0.999);
    }
}
