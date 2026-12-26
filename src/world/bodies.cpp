#include "core/pch.hpp"

#include "world/bodies.hpp"

#include "world/transform.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace encke
{
    namespace
    {
        constexpr f64 kPi = 3.14159265358979323846;

        // The cosine of the star's angle over the ground, zero where it has set,
        // averaged over the disc a sphere of radius 1 shows from `distance`, as a
        // surface facing it weighs the disc. `centre` and `star` are unit, toward
        // each.
        f64 mean_sunlit(f64vec3 const& centre, f64vec3 const& star, f64 distance)
        {
            constexpr u32 kRings = 16;
            constexpr u32 kSteps = 16;

            // The disc is alike on both sides of the plane through the star, so
            // half of it is enough.
            f64vec3 const across = star - centre * glm::dot(star, centre);
            f64 const     length = glm::length(across);
            f64vec3 const hint   = std::abs(centre.y) < 0.9 ? f64vec3{0.0, 1.0, 0.0} : f64vec3{1.0, 0.0, 0.0};
            f64vec3 const side   = length > 1e-9 ? across / length : glm::normalize(glm::cross(centre, hint));
            f64vec3 const other  = glm::cross(centre, side);

            f64 total = 0.0;
            for (u32 ring = 0; ring < kRings; ++ring)
            {
                // Even steps in the squared sine are even in cosine-weighted
                // solid angle. `offset` is how far the ray passes from the centre.
                f64 const offset_squared = (static_cast<f64>(ring) + 0.5) / static_cast<f64>(kRings);
                f64 const sine           = std::sqrt(offset_squared) / distance;
                f64 const cosine         = std::sqrt(1.0 - sine * sine);
                f64 const travelled      = distance * cosine - std::sqrt(1.0 - offset_squared);
                for (u32 step = 0; step < kSteps; ++step)
                {
                    f64 const     angle = kPi * (static_cast<f64>(step) + 0.5) / static_cast<f64>(kSteps);
                    f64vec3 const ray   = centre * cosine +
                                        (side * std::cos(angle) + other * std::sin(angle)) * sine;
                    f64vec3 const normal = ray * travelled - centre * distance;
                    total += std::max(glm::dot(normal, star), 0.0);
                }
            }
            return total / static_cast<f64>(kRings * kSteps);
        }
    }

    bool AtmosphereView::shadows(f64vec3 const& point, f64 around, f64vec3 const& to_star) const
    {
        // The star is so far that the shadow is a cylinder behind the body.
        f64vec3 const from   = point - centre;
        f64 const     along  = glm::dot(from, to_star);
        f64 const     beside = glm::length(from - to_star * along);
        return along + around < 0.0 && beside + around < radius - kGroundDepth;
    }

    optional<Planetlight> planetlight_at(entt::registry const& registry, f64vec3 const& point)
    {
        optional<Planetlight> brightest;
        f64 most = -1.0;
        for (auto const [entity, world, body] : registry.view<WorldTransform const, Body const>().each())
        {
            f64vec3 const centre = world.position + world.rotation * body.centre;
            f64vec3 const toward = centre - point;
            f64 const     length = glm::length(toward);
            if (body.radius <= 0.0 || length <= 0.0)
            {
                continue;
            }

            // Valleys go under the radius; there it fills half the sky, no more.
            f64 const     distance  = std::max(length / body.radius, 1.0 + 1e-6);
            f64vec3 const direction = toward / length;

            Starlight const star = starlight_at(registry, centre).value_or(Starlight{});
            f64 const       lit  = star.illuminance > 0.0 ? mean_sunlit(direction, star.direction, distance) : 0.0;
            f32vec3 const   radiance =
                body.ground_albedo * star.colour * static_cast<f32>(star.illuminance * lit / kPi);

            f64 const sine  = 1.0 / distance;
            f64 const given = static_cast<f64>(radiance.x + radiance.y + radiance.z) * sine * sine;
            if (given > most)
            {
                most      = given;
                brightest = Planetlight{
                    .centre     = centre,
                    .direction  = direction,
                    .sin_radius = sine,
                    .radiance   = radiance,
                };
            }
        }
        return brightest;
    }

    optional<Starlight> starlight_at(entt::registry const& registry, f64vec3 const& point)
    {
        optional<Starlight> brightest;
        for (auto const [entity, world, star] : registry.view<WorldTransform const, Star const>().each())
        {
            f64vec3 const delta       = world.position - point;
            f64 const     illuminance = star.luminous_intensity / glm::dot(delta, delta);
            if (!brightest.has_value() || illuminance > brightest->illuminance)
            {
                brightest = Starlight{
                    .direction   = glm::normalize(delta),
                    .illuminance = illuminance,
                    .colour      = star.colour,
                };
            }
        }
        return brightest;
    }

    optional<Surroundings> surroundings_at(entt::registry const& registry, f64vec3 const& point)
    {
        optional<Surroundings> nearest;
        f64 altitude = std::numeric_limits<f64>::infinity();
        for (auto const [entity, world, body] : registry.view<WorldTransform const, Body const>().each())
        {
            f64vec3 const centre = world.position + world.rotation * body.centre;
            f64vec3 const away   = point - centre;
            f64 const     above  = glm::length(away) - body.radius;
            if (above < altitude)
            {
                altitude = above;
                nearest  = Surroundings{
                    .up            = glm::normalize(away),
                    .ground_albedo = body.ground_albedo,
                    .sky_fill      = body.sky_fill,
                    .altitude      = above,
                };
            }
        }
        return nearest;
    }

    optional<AtmosphereView> atmosphere_at(entt::registry const& registry, f64vec3 const& point)
    {
        optional<AtmosphereView> nearest;
        f64 above_top = std::numeric_limits<f64>::infinity();
        for (auto const [entity, world, body, atmosphere] :
             registry.view<WorldTransform const, Body const, Atmosphere const>().each())
        {
            f64vec3 const centre = world.position + world.rotation * body.centre;
            f64 const     above  = glm::length(point - centre) - body.radius - atmosphere.height;
            if (above < above_top)
            {
                above_top = above;
                nearest   = AtmosphereView{
                    .centre        = centre,
                    .radius        = body.radius,
                    .ground_albedo = body.ground_albedo,
                    .atmosphere    = atmosphere,
                };
            }
        }
        return nearest;
    }
}
