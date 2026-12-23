#include "core/pch.hpp"

#include "ui/instruments/flight_data.hpp"

#include <catch2/catch_test_macros.hpp>

namespace encke::instruments
{
    TEST_CASE("numbers are held a tenth of a second, and follow at once from rest", "[instruments]")
    {
        constexpr f64 kFrame = 1.0 / 60.0;
        Readings      readings;
        FlightData    data;

        // However long it stands still.
        for (u32 frame = 0; frame < 100; ++frame)
        {
            readings.take(data, kFrame);
        }

        // The first change shows; then six frames to each number.
        for (u32 frame = 0; frame < 18; ++frame)
        {
            data.speed = static_cast<f64>(frame + 1);
            readings.take(data, kFrame);
            CAPTURE(frame);
            CHECK(readings.live.speed == data.speed);
            CHECK(readings.held.speed == static_cast<f64>(frame / 6 * 6 + 1));
        }
    }
}
