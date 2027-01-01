#pragma once

namespace encke::physics
{
    // Where something in space is, and how fast it goes, from the body whose
    // sphere of influence it is in, or in the world with none (attractor_at).
    // Left alone it falls, along an ellipse around the body that pulls it. The rail
    // is kept as this and stepped, not as the ellipse: thrust changes it at
    // every step, and inside a planet, which nothing stops a ship from passing
    // through yet, it is not an ellipse.
    struct Rail
    {
        f64vec3 position{0.0};
        f64vec3 velocity{0.0};

        entt::entity around = entt::null;
    };

    // Takes a rail one step on, by velocity Verlet, and returns the velocity
    // that gravity gave it. An orbit neither grows nor shrinks by it, and at 60
    // steps a second one near the Earth is under a millimetre out of place
    // after going round. Coasting costs two gravity_at().
    f64vec3 advance(entt::registry const& registry, Rail& rail, f64 dt);
}
