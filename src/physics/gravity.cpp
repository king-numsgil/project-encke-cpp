#include "core/pch.hpp"

#include "physics/gravity.hpp"

#include "world/bodies.hpp"
#include "world/transform.hpp"

#include <algorithm>
#include <limits>

namespace encke::physics
{
    f64vec3 gravity_at(entt::registry const& registry, f64vec3 const& point)
    {
        f64vec3 best{0.0};
        f64     nearest = std::numeric_limits<f64>::infinity();
        for (auto const [entity, body, world] : registry.view<Body const, WorldTransform const>().each())
        {
            if (body.surface_gravity <= 0.0)
            {
                continue;
            }
            f64vec3 const centre   = world.position + world.rotation * body.centre;
            f64vec3 const toward   = centre - point;
            f64 const     distance = glm::length(toward);
            if (distance <= 0.0 || distance - body.radius >= nearest)
            {
                continue;
            }
            nearest = distance - body.radius;

            // Inverse square outside; held at the surface value within.
            f64 const r = std::max(distance, body.radius);
            best = toward / distance * (body.surface_gravity * (body.radius / r) * (body.radius / r));
        }
        return best;
    }

    f64vec3 up_from(f64vec3 const& gravity)
    {
        return glm::length(gravity) > 0.0 ? -glm::normalize(gravity) : f64vec3{0.0, 1.0, 0.0};
    }
}
