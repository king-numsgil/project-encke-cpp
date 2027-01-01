#pragma once

namespace encke::physics
{
    // On a ship's root beside its ShipSpace: it is flown, by whatever
    // PhysicsWorld::set_flight was given, which is the game's, in C#. The
    // physics world writes all but the id in every step: the velocity and the
    // spin are what the step left the ship with, as her Transform is, and the
    // acceleration is what her engines gave during it. The ship's body has no
    // damping and never sleeps.
    struct ShipFlight
    {
        // Among the flown ships, from 1, for as long as the scene is there.
        u32 id = 0;

        f64vec3 velocity{0.0};       // of its centre of mass, m/s, about the Primary it hangs from, or in the world
        f64vec3 spin{0.0};           // pitch, yaw, roll as pilot_rates(), rad/s
        f64vec3 acceleration{0.0};   // from its engines alone, its frame, m/s^2

        // How its controls stand, for its instruments: the lever, -1 to 1,
        // and the switches.
        f64  throttle = 0.0;
        bool boost    = false;
        bool assist   = true;
    };

    // One flown ship for one step: how it is, and what to do with it. It
    // comes as a ship that nobody flies, coasting.
    struct ShipStep
    {
        u32     id = 0;
        i32     around = -1;                    // Primary::index of the body it is placed from; -1 for the world
        f64vec3 position{0.0};                  // its origin, from there
        f64vec3 velocity{0.0};                  // of its centre of mass, likewise, m/s
        f64quat rotation{1.0, 0.0, 0.0, 0.0};   // from the ship's frame to the world's

        // In the ship's frame, rad/s: as the step begins, and to be set to
        // what it is to be at the end.
        f64vec3 spin{0.0};

        // To be set: from the engines, the ship's frame, m/s^2.
        f64vec3 acceleration{0.0};

        // As ShipFlight's, to be set if they changed.
        f64  throttle = 0.0;
        bool boost    = false;
        bool assist   = true;
    };

    // Called once a step, with every flown ship that has a body, in the order
    // they step in, and with none if there are none: it is the simulation's
    // step too. `step` counts those before it since the physics began.
    using Flight = function<void(span<ShipStep> ships, u64 step, f64 seconds)>;

    // A spin in the ship's frame as pitch, yaw and roll rates: nose up, nose
    // right, right side down. The pilot's directions are those lying back for
    // a burn, as the view domes show them: ahead is the ship's +Y, up its -Z,
    // right its -X.
    f64vec3 pilot_rates(f64vec3 const& spin);
}
