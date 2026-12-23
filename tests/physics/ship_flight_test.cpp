#include "core/pch.hpp"

#include "config/physics.hpp"
#include "physics/components.hpp"
#include "physics/physics_world.hpp"
#include "physics/ship_flight.hpp"
#include "platform/worker_pool.hpp"
#include "world/transform.hpp"

#include <catch2/catch_test_macros.hpp>

namespace encke::physics
{
    namespace
    {
        // The controller's alone; any step would do.
        constexpr f64 kStep = 1.0 / 60.0;

        // The pilot's directions in the ship's frame.
        f64vec3 const kAhead{0.0, 1.0, 0.0};
        f64vec3 const kUp{0.0, 0.0, -1.0};
        f64vec3 const kRight{-1.0, 0.0, 0.0};

        // Which way `direction` starts to move when asked to turn.
        f64vec3 swing(f64vec3 const& turn, f64vec3 const& direction)
        {
            return glm::cross(fly(FlightControls{.turn = turn}, f64vec3{0.0}, kStep).spin, direction);
        }
    }

    TEST_CASE("the controls turn and push the ship the pilot's way", "[flight]")
    {
        CHECK(glm::dot(swing(f64vec3{1.0, 0.0, 0.0}, kAhead), kUp) > 0.0);      // nose up
        CHECK(glm::dot(swing(f64vec3{0.0, 1.0, 0.0}, kAhead), kRight) > 0.0);   // nose right
        CHECK(glm::dot(swing(f64vec3{0.0, 0.0, 1.0}, kUp), kRight) > 0.0);      // top goes right

        auto const push = [](FlightControls const& controls) {
            return fly(controls, f64vec3{0.0}, kStep).acceleration;
        };
        f64 const drive = config::physics().flight.drive_acceleration();
        f64 const boost = config::physics().flight.boost_acceleration();
        f64 const rcs   = config::physics().flight.rcs_acceleration();
        CHECK(push({.thrust = 1.0}) == kAhead * drive);
        CHECK(push({.thrust = 5.0}) == kAhead * drive);
        CHECK(push({.thrust = -1.0}) == -kAhead * rcs);
        CHECK(push({.thrust = 1.0, .boost = true}) == kAhead * boost);
        CHECK(push({.thrust = 0.5, .boost = true}) == kAhead * (0.5 * boost));
        CHECK(push({.boost = true}) == f64vec3{0.0});
        CHECK(push({.thrust = -1.0, .boost = true}) == -kAhead * rcs);
        CHECK(push({.strafe = f64vec2{1.0, 0.0}}) == kRight * rcs);
        CHECK(push({.strafe = f64vec2{0.0, 1.0}}) == kUp * rcs);
    }

    TEST_CASE("assist reaches the rate asked and stops dead; raw keeps its spin", "[flight]")
    {
        f64vec3 spin{0.0};
        auto const run = [&spin](FlightControls const& controls, f64 seconds) {
            for (f64 t = 0.0; t < seconds; t += kStep)
            {
                spin = fly(controls, spin, kStep).spin;
            }
        };

        // Half a stick, half the rate, which takes 5 s to reach.
        FlightControls const half{.turn = f64vec3{0.5, 0.0, 0.0}};
        run(half, 2.5);
        CHECK(std::abs(pilot_rates(spin).x - 0.25 * config::physics().flight.turn_rate()) < 1e-2);
        run(half, 5.0);
        CHECK(std::abs(pilot_rates(spin).x - 0.5 * config::physics().flight.turn_rate()) < 1e-12);
        run({}, 6.0);
        CHECK(spin == f64vec3{0.0});

        run({.turn = f64vec3{0.0, 0.0, 1.0}, .assist = false}, 1.0);
        f64vec3 const spinning = spin;
        CHECK(pilot_rates(spinning).z > 0.0);
        run({.assist = false}, 5.0);
        CHECK(spin == spinning);
    }

    TEST_CASE("a flown ship floats still, burns, coasts and turns half round in 20 s", "[flight][physics]")
    {
        // A box for a hull, no planet, turned so its frame is not the world's.
        entt::registry     registry;
        f64quat const      facing = glm::angleAxis(0.7, glm::normalize(f64vec3{1.0, 2.0, 3.0}));
        entt::entity const ship   = registry.create();
        registry.emplace<Transform>(ship, Transform{.position = f64vec3{1.0e6, 2.0e6, 3.0e6}, .rotation = facing});
        registry.emplace<ShipSpace>(ship, ShipSpace{.mass = 270'000.0});
        registry.emplace<ShipFlight>(ship);
        entt::entity const hull = registry.create();
        registry.emplace<Transform>(hull, Transform{.parent = ship});
        registry.emplace<ShipShape>(hull, ShipShape{
                                              .role  = ShipShape::Role::Hull,
                                              .ship  = ship,
                                              .shape = NodeShape{.kind         = NodeShape::Kind::Box,
                                                                 .half_extents = f64vec3{3.75, 17.5, 3.75}},
                                              .mesh  = nullptr,
                                          });
        propagate_transforms(registry);

        PhysicsWorld physics;
        WorkerPool   pool;
        pool.start(1, "test");
        physics.init(0, config::physics().collision_lod);
        physics.add_static_colliders(registry);

        auto const run = [&](FlightControls const& controls, u32 steps) {
            registry.get<ShipFlight>(ship).controls = controls;
            for (u32 step = 0; step < steps; ++step)
            {
                physics.update(registry, pool, 0.0, true);
            }
        };
        auto const velocity = [&] { return registry.get<ShipFlight>(ship).velocity; };

        f64vec3 const start = registry.get<Transform>(ship).position;
        run({}, 120);
        CHECK(registry.get<Transform>(ship).position == start);
        CHECK(physics.idle());

        // A minute at full thrust: past the 500 m/s Jolt stops at by default,
        // along the bow.
        run({.thrust = 1.0}, 3600);
        run({}, 1);
        f64vec3 const fast = velocity();
        CAPTURE(glm::length(fast));
        CHECK(glm::length(fast - facing * kAhead * config::physics().flight.drive_acceleration() * 60.0) < 0.1);

        // Coasting keeps it, and is not idle.
        run({}, 600);
        CHECK(glm::length(velocity() - fast) < 1e-3);
        CHECK_FALSE(physics.idle());

        // Ten seconds of full stick and ten of none is the 20 s flip.
        run({.turn = f64vec3{1.0, 0.0, 0.0}}, 600);
        run({}, 602);
        f64vec3 const bow = registry.get<Transform>(ship).rotation * kAhead;
        CAPTURE(glm::dot(bow, facing * kAhead));
        CHECK(glm::dot(bow, facing * kAhead) < -0.999);
        CHECK(glm::length(registry.get<ShipFlight>(ship).spin) < 1e-6);

        // A nudge too slow for Jolt's sleep threshold still drifts.
        run({.thrust = -1.0}, 3);
        f64vec3 const nudged = velocity();
        run({}, 120);
        CHECK(glm::length(velocity() - nudged) < 0.01);
    }
}
