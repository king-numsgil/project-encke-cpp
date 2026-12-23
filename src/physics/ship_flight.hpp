#pragma once

namespace encke::physics
{
    // What the pilot asks of a ship, each component -1 to 1; anything past
    // that is clamped. Directions are the pilot's lying back for a burn, as
    // the view domes show them: ahead is the ship's +Y, up its -Z, right its
    // -X.
    struct FlightControls
    {
        // Pitch, yaw, roll: nose up, nose right, right side down.
        f64vec3 turn{0.0};

        // Ahead, the main drive's; astern, the RCS's, since the drive has no
        // reverse.
        f64 thrust = 0.0;

        // The main drive's full thrust is config's kBoostAcceleration, not
        // kDriveAcceleration. Nothing without thrust, and nothing astern.
        bool boost = false;

        // Right and up, on the RCS.
        f64vec2 strafe{0.0};

        // Rate command: `turn` asks for a turn rate, which the RCS works
        // toward, and centred it stops the turn. Off, `turn` is torque, and
        // the ship keeps whatever spin it has. Drift is never cancelled in
        // either.
        bool assist = true;
    };

    // On a ship's root beside its ShipSpace: it is flown. The physics world
    // reads `controls` before every step and writes the rest after deciding
    // it; the ship's body has no damping and never sleeps.
    struct ShipFlight
    {
        FlightControls controls;

        f64vec3 velocity{0.0};       // of its centre of mass, world, m/s
        f64vec3 spin{0.0};           // pitch, yaw, roll as in controls, rad/s
        f64vec3 acceleration{0.0};   // from its engines alone, its frame, m/s^2
    };

    // What the engines do over one step, in the ship's frame.
    struct FlightDemand
    {
        f64vec3 acceleration{0.0};   // m/s^2
        f64vec3 spin{0.0};           // at the step's end, rad/s
    };

    // The flight controller: `spin` is the ship's now, in its own frame.
    // Limits are config's kDrive*, kBoost*, kRcs* and kTurn*.
    FlightDemand fly(FlightControls const& controls, f64vec3 const& spin, f64 seconds);

    // A spin in the ship's frame as pitch, yaw and roll rates.
    f64vec3 pilot_rates(f64vec3 const& spin);
}
