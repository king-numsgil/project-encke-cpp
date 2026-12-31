#include "core/pch.hpp"

#include "config/physics.hpp"
#include "physics/components.hpp"
#include "physics/physics_world.hpp"
#include "physics/ship_flight.hpp"
#include "platform/worker_pool.hpp"
#include "world/transform.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

// What the physics does with a flown ship. How a pilot's controls become
// engines and spin is the game's, in C#: managed/Tests/FlightTests.cs.
namespace encke::physics
{
    TEST_CASE("a spin reads as the pilot's rates", "[flight]")
    {
        f64vec3 const ahead{0.0, 1.0, 0.0};
        f64vec3 const up{0.0, 0.0, -1.0};
        f64vec3 const right{-1.0, 0.0, 0.0};
        CHECK(pilot_rates(glm::cross(ahead, up)).x == 1.0);      // nose up
        CHECK(pilot_rates(glm::cross(ahead, right)).y == 1.0);   // nose right
        CHECK(pilot_rates(glm::cross(up, right)).z == 1.0);      // right side down
    }

    namespace
    {
        // A box for a hull, no planet, turned so its frame is not the world's.
        entt::entity add_ship(entt::registry& registry, f64quat const& facing, f64vec3 const& velocity,
                              f64vec3 const& spin)
        {
            entt::entity const ship = registry.create();
            registry.emplace<Transform>(ship,
                                        Transform{.position = f64vec3{1.0e6, 2.0e6, 3.0e6}, .rotation = facing});
            registry.emplace<ShipSpace>(ship,
                                        ShipSpace{.mass = 270'000.0, .velocity = velocity, .spin = spin, .id = 7});
            registry.emplace<ShipFlight>(ship).id = 7;
            entt::entity const hull = registry.create();
            registry.emplace<Transform>(hull, Transform{.parent = ship});
            registry.emplace<ShipShape>(hull, ShipShape{
                                                  .role  = ShipShape::Role::Hull,
                                                  .ship  = ship,
                                                  .shape = NodeShape{.kind         = NodeShape::Kind::Box,
                                                                     .half_extents = f64vec3{3.75, 17.5, 3.75}},
                                                  .mesh  = nullptr,
                                                  .order = 0,
                                              });
            propagate_transforms(registry);
            return ship;
        }
    }

    TEST_CASE("a ship sets off with the velocity and the spin it is given", "[flight][physics]")
    {
        entt::registry     registry;
        f64quat const      facing = glm::angleAxis(0.7, glm::normalize(f64vec3{1.0, 2.0, 3.0}));
        f64vec3 const      velocity{700.0, -20.0, 3.0};
        f64vec3 const      spin{0.0, 0.1, 0.0};
        entt::entity const ship = add_ship(registry, facing, velocity, spin);

        PhysicsWorld physics;
        WorkerPool   pool;
        pool.start(1, "test");
        physics.init(0, config::physics().collision_lod);
        physics.add_static_colliders(registry);
        f64vec3 const start = registry.get<Transform>(ship).position;
        for (u32 step = 0; step < 60; ++step)
        {
            physics.update(registry, pool, 0.0, true);
        }

        // Made again from what a save would have, it is where it was and as
        // fast to the last bit. Its rotation is made of length 1 on the way,
        // and its spin turns from one frame to another and back.
        vector<ShipStep> const left = physics.ships(registry);
        REQUIRE(left.size() == 1);
        CHECK(left[0].id == 7);
        CHECK(left[0].position == registry.get<Transform>(ship).position);
        {
            entt::registry     next;
            f64quat const      turned = glm::normalize(left[0].rotation);
            entt::entity const again  = add_ship(next, turned, left[0].velocity, left[0].spin);
            next.get<Transform>(again).position = left[0].position;
            // Before it has a body as well as after.
            PhysicsWorld other;
            CHECK(other.ships(next)[0].velocity == left[0].velocity);
            other.init(0, config::physics().collision_lod);
            propagate_transforms(next);
            other.add_static_colliders(next);
            vector<ShipStep> const back = other.ships(next);
            REQUIRE(back.size() == 1);
            CHECK(back[0].position == left[0].position);
            CHECK(glm::length(back[0].rotation - left[0].rotation) < 1e-6);
            CHECK(back[0].velocity == left[0].velocity);
            CHECK(glm::length(back[0].spin - left[0].spin) < 1e-7);
        }
        ShipFlight const& flight = registry.get<ShipFlight>(ship);
        CHECK(glm::length(flight.velocity - velocity) < 1e-3);
        CHECK(glm::length(registry.get<Transform>(ship).position - start - velocity) < 0.1);
        // A roll, as the pilot has it.
        CHECK(glm::length(flight.spin - pilot_rates(spin)) < 1e-4);
        CHECK_FALSE(physics.idle());
    }

    // Entities are numbered in whatever order files load and terrain arrives.
    TEST_CASE("a hull is the same to the last bit whatever its pieces' entities", "[flight][physics]")
    {
        auto const fly = [](bool backwards) {
            entt::registry     registry;
            entt::entity const ship = registry.create();
            registry.emplace<Transform>(ship, Transform{});
            registry.emplace<ShipSpace>(ship, ShipSpace{.mass     = 700'000.0,
                                                        .velocity = f64vec3{3.0, -1.0, 2.0},
                                                        .spin     = f64vec3{0.3, 0.2, -0.1},
                                                        .id       = 1});
            registry.emplace<ShipFlight>(ship).id = 1;
            constexpr u32 kPieces = 40;
            for (u32 made = 0; made < kPieces; ++made)
            {
                u32 const          index = backwards ? kPieces - 1 - made : made;
                f64 const          at    = static_cast<f64>(index);
                entt::entity const piece = registry.create();
                registry.emplace<Transform>(
                    piece, Transform{.position = f64vec3{std::sin(at) * 7.0, at * 1.3, std::cos(at * 1.7) * 5.0},
                                     .rotation = glm::angleAxis(at * 0.37, glm::normalize(f64vec3{1.0, at, 2.0})),
                                     .parent   = ship});
                registry.emplace<ShipShape>(
                    piece, ShipShape{
                               .role  = ShipShape::Role::Hull,
                               .ship  = ship,
                               .shape = NodeShape{.kind         = NodeShape::Kind::Box,
                                                  .half_extents = f64vec3{0.5 + at * 0.03, 0.7, 1.1}},
                               .mesh  = nullptr,
                               .order = index,
                           });
            }
            propagate_transforms(registry);

            PhysicsWorld physics;
            WorkerPool   pool;
            pool.start(1, "test");
            physics.init(0, config::physics().collision_lod);
            physics.add_static_colliders(registry);
            for (u32 step = 0; step < 120; ++step)
            {
                physics.update(registry, pool, 0.0, true);
            }
            return physics.ships(registry)[0];
        };
        ShipStep const forwards  = fly(false);
        ShipStep const backwards = fly(true);
        CHECK(forwards.position == backwards.position);
        CHECK(forwards.rotation == backwards.rotation);
        CHECK(forwards.velocity == backwards.velocity);
    }

    TEST_CASE("a flown ship floats still, burns, coasts and turns as it is told", "[flight][physics]")
    {
        entt::registry     registry;
        f64quat const      facing = glm::angleAxis(0.7, glm::normalize(f64vec3{1.0, 2.0, 3.0}));
        entt::entity const ship   = add_ship(registry, facing, f64vec3{0.0}, f64vec3{0.0});

        PhysicsWorld physics;
        WorkerPool   pool;
        pool.start(1, "test");
        physics.init(0, config::physics().collision_lod);
        physics.add_static_colliders(registry);

        auto const steps = [&](u32 count) {
            for (u32 step = 0; step < count; ++step)
            {
                physics.update(registry, pool, 0.0, true);
            }
        };
        auto const flight = [&]() -> ShipFlight const& { return registry.get<ShipFlight>(ship); };
        f64vec3 const start = registry.get<Transform>(ship).position;

        // Nobody flying it, it stays where it is.
        steps(60);
        CHECK(registry.get<Transform>(ship).position == start);
        CHECK(physics.idle());

        f64vec3 const    ahead{0.0, 1.0, 0.0};
        f64              thrust = 0.0;   // m/s^2
        f64vec3          turn{0.0};      // added to its spin every step
        u64              called = 0;
        optional<u64>    last;
        f64quat          rotation{1.0, 0.0, 0.0, 0.0};   // as it was told
        physics.set_flight([&](span<ShipStep> ships, u64 step, f64 seconds) {
            ++called;
            CHECK((!last.has_value() || step == *last + 1));
            last = step;
            REQUIRE(ships.size() == 1);
            CHECK(ships[0].id == 7);
            CHECK(seconds == static_cast<f64>(static_cast<f32>(1.0 / config::physics().step_hz)));
            rotation              = ships[0].rotation;
            ships[0].acceleration = ahead * thrust;
            ships[0].spin += turn;
            ships[0].throttle = thrust > 0.0 ? 1.0 : 0.0;
        });
        steps(60);
        CHECK(called == 60);
        CHECK(last == 119);
        CHECK(registry.get<Transform>(ship).position == start);
        CHECK(physics.idle());

        // A minute at 3 g: past the 500 m/s Jolt stops at by default, along
        // the bow.
        thrust = 29.4;
        steps(3600);
        CHECK(flight().throttle == 1.0);
        CHECK(flight().acceleration == ahead * thrust);
        // What this step left it with, not what it began with.
        CHECK(flight().velocity == physics.ships(registry)[0].velocity);
        CHECK(glm::length(flight().velocity - facing * ahead * 29.4 * 60.0) < 0.1);
        thrust = 0.0;
        steps(1);
        f64vec3 const fast = flight().velocity;
        CAPTURE(glm::length(fast));
        CHECK(glm::length(fast - facing * ahead * 29.4 * 60.0) < 0.1);

        // Coasting keeps it, and is not idle.
        steps(600);
        CHECK(glm::length(flight().velocity - fast) < 1e-3);
        CHECK_FALSE(physics.idle());

        // Half a turn in twenty seconds, nose up, spinning up and down again.
        f64 const change = 4.0 * 3.14159265358979323846 / 400.0 / 60.0;
        turn             = f64vec3{-change, 0.0, 0.0};
        steps(600);
        CHECK(flight().spin.x > 0.3);
        turn = -turn;
        steps(600);
        turn = f64vec3{0.0};
        steps(1);
        f64vec3 const bow = registry.get<Transform>(ship).rotation * ahead;
        CAPTURE(glm::dot(bow, facing * ahead));
        CHECK(glm::dot(bow, facing * ahead) < -0.999);
        CHECK(glm::length(rotation * ahead - bow) < 1e-5);
        CHECK(glm::length(flight().spin) < 1e-5);

        // A nudge too slow for Jolt's sleep threshold still drifts.
        thrust = 0.2;
        steps(3);
        thrust                 = 0.0;
        f64vec3 const nudged = flight().velocity;
        steps(120);
        CHECK(glm::length(flight().velocity - nudged) < 0.01);
    }
}
