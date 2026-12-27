#include "core/pch.hpp"

#include "render/pointing.hpp"

#include "render/components.hpp"
#include "world/transform.hpp"

#include <cmath>
#include <limits>

namespace encke
{
    Ray ray_through(WorldTransform const& camera, Camera const& lens, f64vec2 const& at, f64 aspect)
    {
        f64 const     up = std::tan(0.5 * lens.vertical_fov);
        f64vec3 const ahead{(2.0 * at.x - 1.0) * up * aspect, (1.0 - 2.0 * at.y) * up, -1.0};
        return Ray{.origin = camera.position, .direction = glm::normalize(camera.rotation * ahead)};
    }

    optional<Pointed> point_at(entt::registry const& registry, Ray const& ray)
    {
        optional<Pointed> found;
        f64               nearest = std::numeric_limits<f64>::infinity();
        for (auto const [entity, world, screen] :
             registry.view<WorldTransform const, InstrumentScreen const>().each())
        {
            if (!screen.lit || !screen.touch.has_value())
            {
                continue;
            }
            // From the eye, so that a ship far from the world's middle loses
            // nothing.
            f64vec3 const scale{world.scale};
            f64vec3 const corner = world.position - ray.origin + world.rotation * (f64vec3{screen.touch->corner} * scale);
            f64vec3 const across = world.rotation * (f64vec3{screen.touch->across} * scale);
            f64vec3 const down   = world.rotation * (f64vec3{screen.touch->down} * scale);

            // Right by down is into the screen, away from whoever reads it.
            f64vec3 const into   = glm::cross(across, down);
            f64 const     facing = glm::dot(into, ray.direction);
            if (facing <= 0.0)
            {
                continue;
            }
            f64 const distance = glm::dot(into, corner) / facing;
            if (distance <= 0.0 || distance >= nearest)
            {
                continue;
            }
            f64vec3 const on = ray.direction * distance - corner;
            f64vec2 const uv{glm::dot(on, across) / glm::dot(across, across), glm::dot(on, down) / glm::dot(down, down)};
            if (uv.x < 0.0 || uv.x >= 1.0 || uv.y < 0.0 || uv.y >= 1.0)
            {
                continue;
            }
            nearest = distance;
            found   = Pointed{.display = screen.index, .at = f32vec2{uv}};
        }
        return found;
    }
}
