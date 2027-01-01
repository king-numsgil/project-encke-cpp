#include "core/pch.hpp"

#include "world/orbits.hpp"
#include "world/transform.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

// The Sun, a planet and a moon as a tree, and how it is drawn from a ship in it.
namespace encke
{
    namespace
    {
        constexpr f64 kPi = 3.14159265358979323846;

        KeplerOrbit orbit(f64 half_axis, f64 eccentricity, f64 pull, f64 mean)
        {
            return KeplerOrbit{.half_axis    = half_axis,
                               .eccentricity = eccentricity,
                               .lowest       = glm::normalize(f64vec3{1.0, 0.5, 0.0}),
                               .onward       = glm::normalize(f64vec3{0.5, -1.0, 2.0}),
                               .mean         = mean,
                               .rate         = std::sqrt(pull / half_axis) / half_axis};
        }

        struct System
        {
            entt::registry registry;
            entt::entity   sun    = registry.create();
            entt::entity   planet = registry.create();
            entt::entity   moon   = registry.create();

            System()
            {
                registry.emplace<Transform>(sun, Transform{.position = f64vec3{5.0e9, -3.0e9, 1.0e9}});
                registry.emplace<Primary>(sun, Primary{.index = 0, .radius = 7.0e8, .surface_gravity = 274.0});
                registry.emplace<Transform>(planet, Transform{.scale = f32vec3{1.2e7f}, .parent = sun});
                registry.emplace<Primary>(planet, Primary{.index           = 1,
                                                          .radius          = 6.4e6,
                                                          .surface_gravity = 9.8,
                                                          .reach           = 9.2e8,
                                                          .orbit           = orbit(1.5e11, 0.02, 1.33e20, 1.0)});
                registry.emplace<Transform>(moon, Transform{.parent = planet});
                registry.emplace<Primary>(moon, Primary{.index           = 2,
                                                        .radius          = 1.7e6,
                                                        .surface_gravity = 1.6,
                                                        .reach           = 6.6e7,
                                                        .orbit           = orbit(3.8e8, 0.3, 4.0e14, -2.0)});
            }
        };
    }

    TEST_CASE("a body goes round its ellipse by Kepler's laws", "[orbits]")
    {
        for (f64 const e : {0.0, 0.05, 0.6, 0.95})
        {
            f64 const         pull = 4.0e14;
            KeplerOrbit const path = orbit(3.8e8, e, pull, 2.5);
            f64 const         spin = std::sqrt(pull * path.half_axis * (1.0 - e * e));
            CAPTURE(e);
            for (f64 const clock : {0.0, 1.0e3, 7.7e5, 3.0e6, 1.0e9})
            {
                // The same energy and the same angular momentum everywhere on it.
                Motion const now    = motion_at(path, clock);
                f64 const    energy = 0.5 * glm::dot(now.velocity, now.velocity) - pull / glm::length(now.position);
                CHECK(std::abs(energy / (-0.5 * pull / path.half_axis) - 1.0) < 1e-10);
                CHECK(std::abs(glm::length(glm::cross(now.position, now.velocity)) / spin - 1.0) < 1e-10);

                // And its velocity is how its place changes.
                f64vec3 const moved = motion_at(path, clock + 0.5).position - motion_at(path, clock - 0.5).position;
                CHECK(glm::length(moved - now.velocity) < 1e-3);
            }
            KeplerOrbit lowest = path;
            lowest.mean        = 0.0;
            CHECK(glm::length(motion_at(lowest, 0.0).position - path.lowest * (path.half_axis * (1.0 - e))) < 1e-6);
            CHECK(glm::length(motion_at(lowest, 2.0 * kPi / path.rate).position - motion_at(lowest, 0.0).position) < 1e-2);
        }
    }

    TEST_CASE("places are taken between bodies without the Sun's distance in them", "[orbits]")
    {
        System      system;
        f64 const   clock = 1.0e6;
        auto const& moon  = *system.registry.get<Primary>(system.moon).orbit;

        // To the last bit, since nothing but the Moon's own place is in it.
        Motion const up = between(system.registry, system.moon, system.planet, clock);
        CHECK(up.position == motion_at(moon, clock).position);
        CHECK(up.velocity == motion_at(moon, clock).velocity);
        CHECK(between(system.registry, system.planet, system.moon, clock).position == -up.position);
        CHECK(between(system.registry, system.moon, system.moon, clock).position == f64vec3{0.0});

        // And from the top's own frame, where the Sun stands.
        CHECK(between(system.registry, system.sun, entt::null, clock).position == f64vec3{5.0e9, -3.0e9, 1.0e9});
        f64vec3 const all = between(system.registry, system.moon, entt::null, clock).position;
        f64vec3 const sum = f64vec3{5.0e9, -3.0e9, 1.0e9} +
                            motion_at(*system.registry.get<Primary>(system.planet).orbit, clock).position + up.position;
        CHECK(glm::length(all - sum) < 1e-3);
    }

    TEST_CASE("whose sphere of influence a place is in", "[orbits]")
    {
        System        system;
        f64 const     clock = 2.0e5;
        f64vec3 const moon  = between(system.registry, system.moon, system.planet, clock).position;
        f64vec3 const aside = glm::normalize(glm::cross(moon, f64vec3{0.0, 1.0, 0.0}));
        auto const    from  = [&](entt::entity around, f64vec3 const& place) {
            return sphere_at(system.registry, around, place, clock);
        };
        CHECK(from(system.planet, f64vec3{7.0e6, 0.0, 0.0}) == system.planet);
        CHECK(from(system.planet, moon + aside * 6.61e7) == system.planet);
        CHECK(from(system.planet, moon + aside * 6.59e7) == system.moon);
        CHECK(from(system.moon, aside * 6.59e7) == system.moon);
        CHECK(from(system.moon, aside * 6.61e7) == system.planet);
        CHECK(from(system.planet, aside * 9.3e8) == system.sun);
        CHECK(from(system.sun, aside * 9.3e18) == system.sun);
        CHECK(from(entt::null, aside) == entt::entity{entt::null});
    }

    TEST_CASE("what is near the ship is drawn in small numbers, wherever she is", "[orbits][transform]")
    {
        System             system;
        entt::entity const ship   = system.registry.create();
        entt::entity const camera = system.registry.create();
        entt::entity const crate  = system.registry.create();
        f64quat const      turned = glm::angleAxis(0.7, glm::normalize(f64vec3{1.0, 2.0, 3.0}));
        f64vec3 const      place{1.9e6, 1.0 / 3.0, -7.0e5};
        f64vec3 const      eye{1.0 / 3.0, 12.1, -0.7};
        system.registry.emplace<Transform>(ship, Transform{.position = place, .rotation = turned, .parent = system.moon});
        system.registry.emplace<Transform>(camera, Transform{.position = eye, .parent = ship});
        system.registry.emplace<Transform>(crate, Transform{.position = place + f64vec3{0.0, 30.0, 0.0}, .parent = system.moon});

        auto const at = [&](entt::entity entity) { return system.registry.get<WorldTransform>(entity); };
        place_primaries(system.registry, 1.0e6);
        CHECK(primaries_clock(system.registry) == 1.0e6);
        propagate_transforms(system.registry, ship);

        // To the last bit as if she stood at the middle of everything.
        CHECK(at(ship).position == f64vec3{0.0});
        CHECK(at(ship).rotation == turned);
        CHECK(at(camera).position == turned * eye);
        CHECK(at(system.moon).position == -place);
        CHECK(glm::length(at(crate).position - f64vec3{0.0, 30.0, 0.0}) < 1e-9);
        f64vec3 const moon = between(system.registry, system.moon, system.planet, 1.0e6).position;
        CHECK(glm::length(at(system.planet).position - (-place - moon)) < 1e-6);
        CHECK(at(system.planet).scale == f32vec3{1.2e7f});

        // About another body, placed where she was, the view does not change.
        f64vec3 const  view  = at(camera).position;
        f64vec3 const  sun   = at(system.sun).position;
        Transform&     local = system.registry.get<Transform>(ship);
        local.position       = place + moon;
        local.parent         = system.planet;
        propagate_transforms(system.registry, ship);
        CHECK(at(camera).position == view);
        CHECK(glm::length(at(system.moon).position + place) < 1e-6);
        CHECK(glm::length(at(system.sun).position - sun) < 1e-3);

        // Without one to begin from, as it always was.
        propagate_transforms(system.registry);
        CHECK(at(system.sun).position == f64vec3{5.0e9, -3.0e9, 1.0e9});
    }
}
