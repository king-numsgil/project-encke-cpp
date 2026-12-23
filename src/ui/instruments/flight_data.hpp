#pragma once

#include "render/components.hpp"
#include "ui/instruments/dome_math.hpp"

namespace encke
{
    class Scene;
}

namespace encke::instruments
{
    // What the instruments show, gathered once a frame, so that no page
    // reads the scene. A page that needs more adds it here and in gather().
    struct FlightData
    {
        f64 altitude = 0.0;       // over the nearest body's radius, metres
        f64 speed    = 0.0;       // m/s
        f64 vertical = 0.0;       // m/s, away from that body

        f64     throttle = 0.0;   // -1 to 1
        f64     engines  = 0.0;   // what they give, in g
        f64vec3 rates{0.0};       // pitch, yaw, roll: up, right, right side down; degrees a second
        bool    assist = true;

        StarAngles bow;           // where it points

        // Where the ship is heading, unit, in the sensor's frame; nullopt
        // too slow to say.
        optional<f64vec3> prograde;

        optional<ViewScreen> dome;   // the extent of the view domes
    };

    // The scene's flown ship, or nullopt with none. World transforms as of the
    // last Scene::update.
    optional<FlightData> gather(Scene const& scene);
}
