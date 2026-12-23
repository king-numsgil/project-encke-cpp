#include "core/pch.hpp"

#include "physics/ship_flight.hpp"

#include "render/config.hpp"

namespace encke::physics
{
    namespace
    {
        // Pitch turns ahead toward up, yaw ahead toward right, roll up toward
        // right: about the ship's -X, +Z and +Y. It is its own inverse.
        f64vec3 swap_frames(f64vec3 const& v)
        {
            return f64vec3{-v.x, v.z, v.y};
        }
    }

    f64vec3 pilot_rates(f64vec3 const& spin)
    {
        return swap_frames(spin);
    }

    FlightDemand fly(FlightControls const& controls, f64vec3 const& spin, f64 seconds)
    {
        f64vec3 const turn   = glm::clamp(controls.turn, -1.0, 1.0);
        f64vec2 const strafe = glm::clamp(controls.strafe, -1.0, 1.0);
        f64 const     thrust = glm::clamp(controls.thrust, -1.0, 1.0);

        // Each axis has its own thrusters, so each is limited alone.
        f64 const     most   = config::kTurnAcceleration * seconds;
        f64vec3 const now    = pilot_rates(spin);
        f64vec3 const change = controls.assist ? glm::clamp(turn * config::kTurnRate - now, -most, most) : turn * most;

        f64 const drive = controls.boost ? config::kBoostAcceleration : config::kDriveAcceleration;
        f64 const ahead = thrust * (thrust > 0.0 ? drive : config::kRcsAcceleration);

        return FlightDemand{
            .acceleration = f64vec3{-strafe.x * config::kRcsAcceleration, ahead,
                                    -strafe.y * config::kRcsAcceleration},
            .spin         = swap_frames(now + change),
        };
    }
}
