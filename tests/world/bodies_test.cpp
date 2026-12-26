#include "core/pch.hpp"

#include "world/bodies.hpp"
#include "world/transform.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace encke
{
    namespace
    {
        entt::entity add_body(entt::registry& registry, f64vec3 const& position, f64 radius, optional<f64> air)
        {
            entt::entity const body = registry.create();
            registry.emplace<Transform>(body, Transform{.position = position});
            registry.emplace<Body>(body, Body{.radius = radius});
            if (air.has_value())
            {
                registry.emplace<Atmosphere>(body, Atmosphere{.height = *air});
            }
            return body;
        }
    }

    TEST_CASE("the atmosphere a point sees is the one whose top is nearest", "[bodies]")
    {
        entt::registry registry;
        CHECK(!atmosphere_at(registry, f64vec3{0.0}).has_value());

        // A large planet with deep air, a small one with thin air a little
        // way off, and an airless moon between them.
        add_body(registry, f64vec3{0.0}, 6'000'000.0, 100'000.0);
        add_body(registry, f64vec3{20'000'000.0, 0.0, 0.0}, 1'000'000.0, 10'000.0);
        add_body(registry, f64vec3{12'000'000.0, 0.0, 0.0}, 500'000.0, nullopt);
        propagate_transforms(registry);

        // Inside the large planet's air.
        optional<AtmosphereView> const low = atmosphere_at(registry, f64vec3{0.0, 6'050'000.0, 0.0});
        REQUIRE(low.has_value());
        CHECK(low->radius == 6'000'000.0);

        // Just above the small planet's air: its top is nearer than the
        // large one's, though the large planet is bigger.
        optional<AtmosphereView> const near_small = atmosphere_at(registry, f64vec3{18'900'000.0, 0.0, 0.0});
        REQUIRE(near_small.has_value());
        CHECK(near_small->radius == 1'000'000.0);
        CHECK(near_small->centre == f64vec3{20'000'000.0, 0.0, 0.0});

        // Standing on the airless moon: the nearest air is still drawn.
        optional<AtmosphereView> const moon = atmosphere_at(registry, f64vec3{12'000'000.0, 500'000.0, 0.0});
        REQUIRE(moon.has_value());
        CHECK(moon->radius == 6'000'000.0);
    }

    TEST_CASE("a planet's light falls off with distance and phase", "[bodies]")
    {
        constexpr f64 kPi     = 3.14159265358979323846;
        constexpr f64 kRadius = 6'000'000.0;
        constexpr f64 kFar    = 1e15;   // the star's distance

        entt::registry registry;
        CHECK(!planetlight_at(registry, f64vec3{0.0}).has_value());

        entt::entity const planet = add_body(registry, f64vec3{0.0}, kRadius, nullopt);
        registry.get<Body>(planet).ground_albedo = f32vec3{0.5f};

        // 1000 lux, from +Y.
        entt::entity const star = registry.create();
        registry.emplace<Transform>(star, Transform{.position = f64vec3{0.0, kFar, 0.0}});
        registry.emplace<Star>(star, Star{.luminous_intensity = 1000.0 * kFar * kFar});
        propagate_transforms(registry);

        f64 const ground = 0.5 * 1000.0 / kPi;   // under the star
        auto const at    = [&](f64vec3 const& point) { return *planetlight_at(registry, point); };
        auto const near  = [](f64 value, f64 wanted, f64 within) { return std::abs(value - wanted) <= within * wanted; };

        // Close over the lit pole it is the ground below; from afar the whole
        // face, two thirds of that, as a Lambertian sphere's is.
        Planetlight const low = at(f64vec3{0.0, kRadius * 1.0001, 0.0});
        CHECK(low.direction.y == -1.0);
        CHECK(near(low.radiance.x, ground, 0.02));
        Planetlight const full = at(f64vec3{0.0, kRadius * 1000.0, 0.0});
        CHECK(near(full.radiance.x, ground * 2.0 / 3.0, 0.01));
        CHECK(near(full.sin_radius, 1e-3, 1e-9));

        // At quarter phase a sphere gives 1 / pi of what it does full.
        CHECK(near(at(f64vec3{kRadius * 1000.0, 0.0, 0.0}).radiance.x, ground * 2.0 / 3.0 / kPi, 0.02));

        // Nothing from its night side; a crescent past the terminator, though
        // the star has set on the ground below.
        CHECK(at(f64vec3{0.0, -kRadius * 1.1, 0.0}).radiance.x == 0.0f);
        CHECK(at(glm::normalize(f64vec3{1.0, -0.1, 0.0}) * kRadius * 1.1).radiance.x > 0.0f);

        // Under the radius, as in a valley: still a number.
        CHECK(near(at(f64vec3{0.0, kRadius * 0.999, 0.0}).radiance.x, ground, 0.02));

        // The body giving the most light, not the nearest one.
        entt::entity const pebble = add_body(registry, f64vec3{0.0, kRadius * 1.5, 0.0}, 1000.0, nullopt);
        registry.get<Body>(pebble).ground_albedo = f32vec3{0.5f};
        propagate_transforms(registry);
        CHECK(at(f64vec3{0.0, kRadius * 1.4, 0.0}).direction.y == -1.0);
    }
}
