#pragma once

namespace encke::physics
{
    // The body that pulls on something, all others left out.
    struct Attractor
    {
        entt::entity entity = entt::null;
        f64vec3      centre{0.0};             // where `point` is given from
        f64          radius          = 0.0;
        f64          surface_gravity = 0.0;   // m/s^2 at the radius
    };

    // Which pulls at `point`. In the sphere of influence of `around`, a Primary
    // that `point` is from the centre of, that one and no other. With none, `point`
    // is in the world, and it is the Body whose surface is nearest of those that
    // pull. Nullopt if nothing does, or at its very centre.
    optional<Attractor> attractor_at(entt::registry const& registry, f64vec3 const& point,
                                     entt::entity around = entt::null);

    // The acceleration of gravity at `point`, toward that body's centre.
    f64vec3 gravity_at(entt::registry const& registry, f64vec3 const& point, entt::entity around = entt::null);

    // Away from gravity, or +Y where there is none.
    f64vec3 up_from(f64vec3 const& gravity);
}
