#pragma once

namespace encke::physics
{
    // The body that pulls on something, all others left out.
    struct Attractor
    {
        entt::entity entity = entt::null;
        f64vec3      centre{0.0};             // world
        f64          radius          = 0.0;
        f64          surface_gravity = 0.0;   // m/s^2 at the radius
    };

    // Which pulls at `point`: of those that do, the one whose surface is
    // nearest. Nullopt with none, or at its very centre.
    optional<Attractor> attractor_at(entt::registry const& registry, f64vec3 const& point);

    // The acceleration of gravity at `point`, toward that body's centre.
    f64vec3 gravity_at(entt::registry const& registry, f64vec3 const& point);

    // Away from gravity, or +Y where there is none.
    f64vec3 up_from(f64vec3 const& gravity);
}
