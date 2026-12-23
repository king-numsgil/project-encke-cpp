#include "core/pch.hpp"

#include "physics/ship_flight.hpp"

namespace encke::physics
{
    f64vec3 pilot_rates(f64vec3 const& spin)
    {
        // Pitch turns ahead toward up, yaw ahead toward right, roll up toward
        // right: about the ship's -X, +Z and +Y.
        return f64vec3{-spin.x, spin.z, spin.y};
    }
}
