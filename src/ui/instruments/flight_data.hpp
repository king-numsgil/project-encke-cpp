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
        // About the body that pulls on the ship; over the nearest one, if none does.
        f64 altitude = 0.0;       // over its radius, metres
        f64 speed    = 0.0;       // m/s
        f64 vertical = 0.0;       // m/s, away from that body

        f64     throttle = 0.0;   // -1 to 1
        bool    boost    = false;
        f64     engines  = 0.0;   // what they give, in g
        f64vec3 rates{0.0};       // pitch, yaw, roll: up, right, right side down; degrees a second
        bool    assist = true;

        // The body that pulls on the ship, and how she goes about it: from its
        // centre, in axes that do not turn, metres and m/s. No pull, none.
        f64vec3 place{0.0};
        f64vec3 velocity{0.0};
        f64     body_radius = 0.0;
        f64     body_air    = 0.0;   // the top of its atmosphere over the radius
        f64     body_pull   = 0.0;   // its gravitational parameter, m^3/s^2
        i32     body        = -1;    // its Primary::index
        f64     clock       = 0.0;   // the time the planets are at, seconds

        StarAngles bow;           // where it points

        // Where the ship is heading, unit, in the sensor's frame; nullopt
        // too slow to say.
        optional<f64vec3> prograde;

        optional<ViewScreen> dome;   // the extent of the view domes

        bool operator==(FlightData const&) const = default;
    };

    // What the instruments draw from: `live` for whatever moves, `held` for
    // numbers, which cannot be read if they change every frame.
    struct Readings
    {
        FlightData live;
        FlightData held;

        // Takes this frame's. `held` follows every style::kNumberSeconds, and
        // at once after standing still, so that what it shows depends on
        // how the ship has moved and not on when the engine started.
        void take(FlightData const& data, f64 seconds);

    private:
        f64 since_ = 1e9;
    };

    // The scene's flown ship, or nullopt with none. World transforms as of the
    // last Scene::update.
    optional<FlightData> gather(Scene const& scene);
}
