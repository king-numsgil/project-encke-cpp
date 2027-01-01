#include "core/pch.hpp"

#include "world/orbits.hpp"

#include "world/transform.hpp"

#include <cmath>

namespace encke
{
    namespace
    {
        constexpr f64 kTurn = 2.0 * 3.14159265358979323846;

        struct OrbitClock
        {
            f64 seconds = 0.0;
        };

        // A Primary from the one above it, or from the top's frame.
        Motion local_motion(entt::registry const& registry, entt::entity entity, f64 clock)
        {
            Primary const& primary = registry.get<Primary>(entity);
            return primary.orbit.has_value() ? motion_at(*primary.orbit, clock)
                                             : Motion{.position = registry.get<Transform>(entity).position};
        }
    }

    Motion motion_at(KeplerOrbit const& orbit, f64 clock)
    {
        f64 const e    = orbit.eccentricity;
        f64 const mean = std::remainder(orbit.mean + orbit.rate * clock, kTurn);

        // Kepler's equation for the angle about the ellipse's middle, by Newton.
        // From here it converges for every ellipse.
        f64 angle = mean + std::copysign(e, mean);
        for (u32 round = 0; round < 30; ++round)
        {
            f64 const step = (angle - e * std::sin(angle) - mean) / (1.0 - e * std::cos(angle));
            angle -= step;
            if (std::abs(step) < 1e-15)
            {
                break;
            }
        }

        f64 const sine   = std::sin(angle);
        f64 const cosine = std::cos(angle);
        f64 const narrow = std::sqrt(1.0 - e * e);
        f64 const speed  = orbit.half_axis * orbit.rate / (1.0 - e * cosine);
        return Motion{
            .position = orbit.lowest * (orbit.half_axis * (cosine - e)) + orbit.onward * (orbit.half_axis * narrow * sine),
            .velocity = orbit.lowest * (-speed * sine) + orbit.onward * (speed * narrow * cosine),
        };
    }

    entt::entity primary_of(entt::registry const& registry, entt::entity entity)
    {
        Transform const* const transform = registry.try_get<Transform>(entity);
        return transform != nullptr && registry.valid(transform->parent) && registry.all_of<Primary>(transform->parent)
                   ? transform->parent
                   : entt::entity{entt::null};
    }

    Motion between(entt::registry const& registry, entt::entity from, entt::entity to, f64 clock)
    {
        auto const above = [&](entt::entity low, entt::entity high) {
            while (low != entt::null && low != high)
            {
                low = primary_of(registry, low);
            }
            return low == high;
        };

        Motion sum;
        for (; !above(to, from); from = primary_of(registry, from))
        {
            Motion const step = local_motion(registry, from, clock);
            sum.position += step.position;
            sum.velocity += step.velocity;
        }
        for (; to != from; to = primary_of(registry, to))
        {
            Motion const step = local_motion(registry, to, clock);
            sum.position -= step.position;
            sum.velocity -= step.velocity;
        }
        return sum;
    }

    entt::entity sphere_at(entt::registry const& registry, entt::entity around, f64vec3 const& place, f64 clock)
    {
        if (around == entt::null)
        {
            return around;
        }
        entt::entity const above = primary_of(registry, around);
        if (above != entt::null && glm::length(place) > registry.get<Primary>(around).reach)
        {
            return above;
        }
        for (auto const [entity, primary] : registry.view<Primary const>().each())
        {
            if (primary.orbit.has_value() && primary_of(registry, entity) == around &&
                glm::length(place - motion_at(*primary.orbit, clock).position) < primary.reach)
            {
                return entity;
            }
        }
        return around;
    }

    void place_primaries(entt::registry& registry, f64 clock)
    {
        registry.ctx().insert_or_assign(OrbitClock{clock});
        for (auto const [entity, primary, transform] : registry.view<Primary const, Transform>().each())
        {
            if (primary.orbit.has_value())
            {
                transform.position = motion_at(*primary.orbit, clock).position;
            }
        }
    }

    f64 primaries_clock(entt::registry const& registry)
    {
        OrbitClock const* const clock = registry.ctx().find<OrbitClock>();
        return clock != nullptr ? clock->seconds : 0.0;
    }
}
