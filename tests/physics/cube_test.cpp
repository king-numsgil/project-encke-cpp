#include "core/pch.hpp"

#include "config/physics.hpp"
#include "physics/components.hpp"
#include "physics/gravity.hpp"
#include "physics/physics_world.hpp"
#include "physics/rail.hpp"
#include "physics/ship_flight.hpp"
#include "platform/worker_pool.hpp"
#include "world/bodies.hpp"
#include "world/transform.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

// What falls in space: rails, and the cube around the player's ship.
namespace encke::physics
{
    namespace
    {
        constexpr f64 kPi = 3.14159265358979323846;

        // Off the world's middle, as the game's is.
        f64vec3 const kCentre{1.0e6, -6.1e6, -7.0e5};

        // The physics' own, which it has as an f32.
        f64 seconds_a_step()
        {
            return static_cast<f64>(static_cast<f32>(1.0 / config::physics().step_hz));
        }

        // Its gravitational parameter, m^3/s^2.
        f64 add_planet(entt::registry& registry, f64 radius)
        {
            entt::entity const planet = registry.create();
            registry.emplace<Transform>(planet, Transform{.position = kCentre});
            registry.emplace<Body>(planet, Body{.radius = radius, .surface_gravity = 9.81});
            propagate_transforms(registry);
            return 9.81 * radius * radius;
        }

        // A box for a hull and a box of air in it, well inside: what touches the
        // hull from outside is not to reach the air.
        entt::entity add_ship(entt::registry& registry, u32 id, f64vec3 const& position, f64vec3 const& velocity)
        {
            entt::entity const ship = registry.create();
            registry.emplace<Transform>(ship, Transform{.position = position});
            registry.emplace<ShipSpace>(
                ship, ShipSpace{.mass = 270'000.0, .velocity = velocity, .spin = f64vec3{0.0}, .id = id});
            registry.emplace<ShipFlight>(ship).id = id;
            for (ShipShape::Role const role : {ShipShape::Role::Hull, ShipShape::Role::Volume})
            {
                // Its centre of mass is not at its origin.
                entt::entity const piece = registry.create();
                registry.emplace<Transform>(piece, Transform{.position = f64vec3{0.0, 10.0, 0.0}, .parent = ship});
                registry.emplace<ShipShape>(piece, ShipShape{
                                                       .role  = role,
                                                       .ship  = ship,
                                                       .shape = NodeShape{.kind         = NodeShape::Kind::Box,
                                                                          .half_extents = role == ShipShape::Role::Hull
                                                                                              ? f64vec3{4.0, 17.5, 4.0}
                                                                                              : f64vec3{2.0, 8.0, 2.0}},
                                                       .mesh  = nullptr,
                                                       .order = 0,
                                                   });
            }
            propagate_transforms(registry);
            return ship;
        }

        struct World
        {
            entt::registry registry;
            PhysicsWorld   physics;
            WorkerPool     pool;

            void start()
            {
                pool.start(1, "test");
                physics.init(0, config::physics().collision_lod);
                physics.add_static_colliders(registry);
            }

            void run(u64 steps)
            {
                for (u64 step = 0; step < steps; ++step)
                {
                    physics.update(registry, pool, 0.0, true);
                }
            }

            entt::entity add_box(f64vec3 const& position, f32 size)
            {
                entt::entity const box = registry.create();
                registry.emplace<Transform>(box, Transform{.position = position, .scale = f32vec3{size}});
                physics.add_box(registry, box);
                return box;
            }
        };
    }

    TEST_CASE("a rail goes round its ellipse in the time Kepler gives it", "[physics][cube]")
    {
        entt::registry registry;
        f64 const      mu = add_planet(registry, 6.371e6);

        // 400 km over the Earth at the lowest, 2000 km at the highest.
        f64 const     low    = 6.771e6;
        f64 const     high   = 8.371e6;
        f64 const     half   = 0.5 * (low + high);
        f64 const     fast   = std::sqrt(mu * (2.0 / low - 1.0 / half));
        f64 const     slow   = std::sqrt(mu * (2.0 / high - 1.0 / half));
        f64 const     period = 2.0 * kPi * std::sqrt(half * half * half / mu);
        f64vec3 const start  = kCentre + f64vec3{low, 0.0, 0.0};

        // To the apsides, which are not on a step: what is left of the time is
        // under one, and goes straight on.
        f64 const  dt = 1.0 / 60.0;
        Rail       rail{.position = start, .velocity = f64vec3{0.0, 0.0, fast}};
        u64        taken = 0;
        auto const to    = [&](f64 seconds) {
            for (; static_cast<f64>(taken) * dt < seconds; ++taken)
            {
                advance(registry, rail, dt);
            }
            return rail.position + rail.velocity * (seconds - static_cast<f64>(taken) * dt);
        };
        f64vec3 const highest = to(0.5 * period);
        CAPTURE(glm::length(highest - (kCentre - f64vec3{high, 0.0, 0.0})));
        CHECK(glm::length(highest - (kCentre - f64vec3{high, 0.0, 0.0})) < 0.01);
        CHECK(std::abs(glm::length(rail.velocity) - slow) < 1e-3);
        f64vec3 const back = to(period);
        CAPTURE(glm::length(back - start));
        CHECK(glm::length(back - start) < 0.01);
    }

    TEST_CASE("a ship that coasts comes round, and is weightless inside", "[physics][cube]")
    {
        // A small planet, so that it does not take 92 minutes of steps.
        World     world;
        f64 const mu     = add_planet(world.registry, 1.0e5);
        f64 const radius = 1.1e5;
        f64 const period = 2.0 * kPi * std::sqrt(radius * radius * radius / mu);
        f64 const speed  = std::sqrt(mu / radius);

        // By its centre of mass, which is what falls.
        f64vec3 const      middle{0.0, 10.0, 0.0};
        f64vec3 const      start = kCentre + f64vec3{radius, 0.0, 0.0} - middle;
        f64vec3 const      velocity{0.0, 0.0, speed};
        entt::entity const ship = add_ship(world.registry, 1, start, velocity);
        world.registry.emplace<CubeOwner>(ship);
        world.start();

        f64vec3 const      in_ship{1.0, 12.0, 0.5};
        entt::entity const crate = world.add_box(start + in_ship, 0.5f);
        world.run(1);
        REQUIRE(world.registry.get<RigidBody>(crate).space == ship);

        f64 const dt    = seconds_a_step();
        u64 const steps = static_cast<u64>(period / dt);
        world.run(steps - 1);

        vector<ShipStep> const ships = world.physics.ships(world.registry);
        REQUIRE(ships.size() == 1);
        f64vec3 const back = ships[0].position + ships[0].velocity * (period - static_cast<f64>(steps) * dt);
        CAPTURE(glm::length(back - start));
        CHECK(glm::length(back - start) < 0.01);
        CHECK(std::abs(glm::length(ships[0].velocity) - speed) < 1e-6);

        // Twelve minutes loose in the air aboard, and it has not moved.
        CAPTURE(glm::length(world.registry.get<RigidBody>(crate).position - in_ship));
        CHECK(glm::length(world.registry.get<RigidBody>(crate).position - in_ship) < 1e-3);
    }

    TEST_CASE("what floats in the cube falls on an orbit of its own", "[physics][cube]")
    {
        World              world;
        f64 const          mu     = add_planet(world.registry, 6.371e6);
        f64 const          radius = 6.771e6;
        f64vec3 const      velocity{0.0, 0.0, std::sqrt(mu / radius)};
        entt::entity const ship =
            add_ship(world.registry, 1, kCentre + f64vec3{radius, -10.0, 0.0}, velocity);
        world.registry.emplace<CubeOwner>(ship);
        world.start();

        // Five kilometres over the ship and as fast, where less pulls on it.
        f64vec3 const      from = kCentre + f64vec3{radius + 5000.0, 0.0, 0.0};
        entt::entity const crate = world.add_box(from, 1.0f);
        Rail               rail{.position = from, .velocity = velocity};
        for (u32 step = 0; step < 3600; ++step)
        {
            advance(world.registry, rail, seconds_a_step());
        }
        world.run(3600);

        RigidBody const& body = world.registry.get<RigidBody>(crate);
        CAPTURE(glm::length(body.position - rail.position));
        CHECK_FALSE(body.outside);
        CHECK(glm::length(body.position - rail.position) < 0.05);
        // Beside the ship it would be out by this, if it fell as she does.
        f64vec3 const apart = body.position - world.registry.get<RigidBody>(ship).position;
        CHECK(apart.x - 5010.0 + 10.0 > 10.0);
    }

    TEST_CASE("held, an orbit waits, and goes on as it was", "[physics][cube]")
    {
        World              world;
        f64 const          mu     = add_planet(world.registry, 6.371e6);
        f64 const          radius = 6.771e6;
        f64vec3 const      start  = kCentre + f64vec3{radius, -10.0, 0.0};
        f64vec3 const      velocity{0.0, 0.0, std::sqrt(mu / radius)};
        entt::entity const ship = add_ship(world.registry, 1, start, velocity);
        world.registry.emplace<CubeOwner>(ship);
        world.start();
        // Loose, 3 km over her: it would drift off in an orbit of its own.
        entt::entity const crate = world.add_box(start + f64vec3{3000.0, 0.0, 0.0}, 1.0f);

        world.physics.hold_orbits(true);
        world.run(300);
        CHECK(world.physics.idle());
        CHECK(world.registry.get<RigidBody>(ship).position == start);
        CHECK(world.registry.get<ShipFlight>(ship).velocity == velocity);
        CHECK(world.registry.get<RigidBody>(crate).position == start + f64vec3{3000.0, 0.0, 0.0});

        // Burning, she gets faster and stays; stopped, all is still again.
        world.physics.set_flight([](span<ShipStep> ships, u64, f64) {
            ships[0].acceleration = f64vec3{0.0, 9.81, 0.0};
        });
        world.run(60);
        CHECK_FALSE(world.physics.idle());
        world.physics.set_flight({});
        world.run(1);
        f64vec3 const burned = world.registry.get<ShipFlight>(ship).velocity;
        CHECK(std::abs(burned.y - 9.81) < 1e-3);
        CHECK(burned.z == velocity.z);
        CHECK(glm::length(world.registry.get<RigidBody>(ship).position - start) < 0.2);

        world.physics.hold_orbits(false);
        world.run(1);
        CHECK_FALSE(world.physics.idle());
        world.run(59);
        f64 const along = world.registry.get<RigidBody>(ship).position.z - start.z;
        CHECK(std::abs(along - velocity.z) < 1.0);
    }

    TEST_CASE("a burning ship keeps pushing what is at her bow", "[physics][cube]")
    {
        World              world;
        entt::entity const ship = add_ship(world.registry, 1, kCentre, f64vec3{0.0, 0.0, 7000.0});
        world.registry.emplace<CubeOwner>(ship);
        world.start();

        // The hull ends at 27.5 m.
        entt::entity const crate = world.add_box(kCentre + f64vec3{0.0, 28.6, 0.0}, 2.0f);
        world.run(1);
        CHECK(world.registry.get<ShipFlight>(ship).velocity == f64vec3{0.0, 0.0, 7000.0});

        // A minute at 3 g is 1.8 km/s, less for the crate's 8 t, at Jolt's
        // thousand kilograms a cubic metre.
        f64 const expected = 29.4 * 60.0 * 270.0 / 278.0;
        world.physics.set_flight([](span<ShipStep> ships, u64, f64) {
            ships[0].acceleration = f64vec3{0.0, 29.4, 0.0};
            ships[0].spin         = f64vec3{0.0};
        });
        world.run(3600);
        world.physics.set_flight({});
        world.run(1);

        f64vec3 const fast  = world.registry.get<ShipFlight>(ship).velocity;
        f64vec3 const apart = world.registry.get<RigidBody>(crate).position - world.registry.get<RigidBody>(ship).position;
        CAPTURE(fast.x, fast.y, fast.z, apart.x, apart.y, apart.z);
        CHECK(std::abs(fast.y - expected) < 0.1);
        CHECK(std::abs(fast.z - 7000.0) < 0.1);
        CHECK(std::abs(apart.y - 28.5) < 0.1);
        CHECK(std::abs(apart.x) < 1.0);
        CHECK(std::abs(apart.z) < 1.0);
    }

    TEST_CASE("a ship passes through the cube of another", "[physics][cube]")
    {
        World              world;
        entt::entity const owner = add_ship(world.registry, 1, kCentre, f64vec3{0.0, 0.0, 7000.0});
        world.registry.emplace<CubeOwner>(owner);

        // 30 km ahead, coming the other way half a kilometre to the side.
        f64vec3 const      from = kCentre + f64vec3{500.0, 0.0, 30'000.0};
        f64vec3 const      velocity{0.0, 0.0, 5000.0};
        entt::entity const other = add_ship(world.registry, 2, from, velocity);
        world.start();

        // It burns all the way, in Jolt or not.
        f64 const push = 1.0;
        world.physics.set_flight([&](span<ShipStep> ships, u64, f64) {
            for (ShipStep& ship : ships)
            {
                ship.acceleration = f64vec3{ship.id == 2 ? push : 0.0, 0.0, 0.0};
            }
        });
        RigidBody const& body  = world.registry.get<RigidBody>(other);
        auto const       check = [&](u64 steps, bool outside) {
            world.run(steps - world.physics.steps());
            f64 const t = static_cast<f64>(steps) * seconds_a_step();
            CAPTURE(steps, body.position.x - from.x, body.position.z - from.z);
            CHECK(body.outside == outside);
            CHECK(glm::length(body.position - (from + velocity * t + f64vec3{0.5 * push * t * t, 0.0, 0.0})) < 0.5);
        };
        // They close at 2 km/s: in at 10 km, out at 11 km past her.
        check(60, true);
        check(590, true);
        check(610, false);
        check(1200, false);
        check(1300, true);
        CHECK(world.registry.get<ShipFlight>(owner).velocity == f64vec3{0.0, 0.0, 7000.0});
    }
}
