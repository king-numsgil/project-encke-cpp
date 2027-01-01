#include "core/pch.hpp"

#include "physics/rail.hpp"

#include "physics/gravity.hpp"

namespace encke::physics
{
    f64vec3 advance(entt::registry const& registry, Rail& rail, f64 dt)
    {
        f64vec3 const here = gravity_at(registry, rail.position, rail.around);
        rail.position += (rail.velocity + here * (0.5 * dt)) * dt;
        f64vec3 const fallen = (here + gravity_at(registry, rail.position, rail.around)) * (0.5 * dt);
        rail.velocity += fallen;
        return fallen;
    }
}
