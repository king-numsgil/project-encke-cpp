#pragma once

namespace encke::physics
{
    // The acceleration of gravity at `point`: toward the centre of the
    // pulling body whose surface is nearest.
    f64vec3 gravity_at(entt::registry const& registry, f64vec3 const& point);

    // Away from gravity, or +Y where there is none.
    f64vec3 up_from(f64vec3 const& gravity);
}
