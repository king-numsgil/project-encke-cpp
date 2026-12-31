#include "core/pch.hpp"

#include "physics/gravity.hpp"

#include "world/bodies.hpp"
#include "world/transform.hpp"

#include <algorithm>
#include <limits>

namespace encke::physics
{
    optional<Attractor> attractor_at(entt::registry const& registry, f64vec3 const& point)
    {
        optional<Attractor> best;
        f64                 nearest = std::numeric_limits<f64>::infinity();
        for (auto const [entity, body, world] : registry.view<Body const, WorldTransform const>().each())
        {
            if (body.surface_gravity <= 0.0)
            {
                continue;
            }
            f64vec3 const centre   = world.position + world.rotation * body.centre;
            f64 const     distance = glm::length(centre - point);
            if (distance <= 0.0 || distance - body.radius >= nearest)
            {
                continue;
            }
            nearest = distance - body.radius;
            best    = Attractor{.entity          = entity,
                                .centre          = centre,
                                .radius          = body.radius,
                                .surface_gravity = body.surface_gravity};
        }
        return best;
    }

    f64vec3 gravity_at(entt::registry const& registry, f64vec3 const& point)
    {
        optional<Attractor> const body = attractor_at(registry, point);
        if (!body.has_value())
        {
            return f64vec3{0.0};
        }
        f64vec3 const toward   = body->centre - point;
        f64 const     distance = glm::length(toward);

        // Inverse square outside; held at the surface value within.
        f64 const r = std::max(distance, body->radius);
        return toward / distance * (body->surface_gravity * (body->radius / r) * (body->radius / r));
    }

    f64vec3 up_from(f64vec3 const& gravity)
    {
        return glm::length(gravity) > 0.0 ? -glm::normalize(gravity) : f64vec3{0.0, 1.0, 0.0};
    }
}
