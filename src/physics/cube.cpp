#include "core/pch.hpp"

#include "physics/world_impl.hpp"

#include "config/physics.hpp"
#include "core/log.hpp"
#include "physics/components.hpp"
#include "physics/gravity.hpp"
#include "physics/rail.hpp"

#include <algorithm>
#include <cmath>

// What falls in space. The world's space is a cube around one ship, its owner,
// and moves along her rail, in f64. Jolt has what is in the cube, relative to
// it, so its f32 velocities are small ones; what is outside has only its rail.
namespace encke::physics
{
    namespace
    {
        // The owner strays from the middle by the rounding of its rotation about
        // its centre of mass. Less than this, metres, is not worth moving
        // everything for, and its place in the world is right all the same.
        constexpr f64 kStray = 1.0e-9;

        // How far along the farthest axis: a cube's idea of distance.
        f64 farthest(f64vec3 const& v)
        {
            return std::max({std::abs(v.x), std::abs(v.y), std::abs(v.z)});
        }
    }

    PhysicsWorld::Impl::Motion PhysicsWorld::Impl::motion(RigidBody const& rigid) const
    {
        JPH::BodyLockRead const lock{world().system->GetBodyLockInterfaceNoLock(), body_id(rigid)};
        if (!lock.Succeeded())
        {
            return Motion{.position = rigid.position,
                          .centre   = rigid.position,
                          .velocity = rigid.velocity,
                          .rotation = rigid.rotation,
                          .spin     = rigid.spin};
        }
        JPH::Body const& body = lock.GetBody();
        if (rigid.outside)
        {
            f64vec3 const centre = from_jolt_vector(body.GetShape()->GetCenterOfMass());
            return Motion{.position = rigid.position,
                          .centre   = rigid.position + rigid.rotation * centre,
                          .velocity = rigid.velocity,
                          .rotation = rigid.rotation,
                          .spin     = rigid.spin};
        }
        Space const& space = world();
        return Motion{.position = space.to_world(from_jolt(body.GetPosition())),
                      .centre   = space.to_world(from_jolt(body.GetCenterOfMassPosition())),
                      .velocity = space.velocity + from_jolt_vector(body.GetLinearVelocity()),
                      .rotation = from_jolt(body.GetRotation()),
                      .spin     = from_jolt_vector(body.GetAngularVelocity())};
    }

    f64vec3 PhysicsWorld::Impl::pull(entt::registry const& registry, f64vec3 const& point,
                                     f64vec3 const& on_owner) const
    {
        if (!cube())
        {
            return gravity_at(registry, point);
        }
        return orbits_held ? f64vec3{0.0} : gravity_at(registry, point) - on_owner;
    }

    void PhysicsWorld::Impl::in_vacuum(JPH::BodyCreationSettings& settings)
    {
        settings.mLinearDamping     = 0.0f;
        settings.mAngularDamping    = 0.0f;
        settings.mMaxLinearVelocity = static_cast<f32>(config::physics().flight.max_speed);
        settings.mAllowSleeping     = false;
    }

    void PhysicsWorld::Impl::begin_cube(entt::registry& registry, entt::entity owner, f64vec3 const& velocity)
    {
        f64vec3 const centre = motion(registry.get<RigidBody>(owner)).centre;
        cube_owner           = owner;
        shift_cube(registry, centre - world().position, to_jolt_vector(velocity - world().velocity));
        world().position = centre;
        world().velocity = velocity;

        // What was made before was made for a world with air in it.
        for (auto const [entity, rigid] : registry.view<RigidBody>().each())
        {
            if (rigid.space != entt::null)
            {
                continue;
            }
            JPH::BodyLockWrite const lock{world().system->GetBodyLockInterfaceNoLock(), body_id(rigid)};
            if (lock.Succeeded())
            {
                JPH::Body&             body   = lock.GetBody();
                JPH::MotionProperties& moving = *body.GetMotionProperties();
                moving.SetLinearDamping(0.0f);
                moving.SetAngularDamping(0.0f);
                moving.SetMaxLinearVelocity(static_cast<f32>(config::physics().flight.max_speed));
                body.SetAllowSleeping(false);
            }
        }
        log::info("physics: a cube of %.0f km around the ship", config::physics().cube.size / 1000.0);
    }

    void PhysicsWorld::Impl::shift_cube(entt::registry& registry, f64vec3 const& by, JPH::Vec3 faster)
    {
        JPH::BodyInterface& bodies = world().system->GetBodyInterface();
        for (auto const [entity, rigid] : registry.view<RigidBody>().each())
        {
            if (rigid.space != entt::null || rigid.outside)
            {
                continue;
            }
            JPH::BodyID const id = body_id(rigid);
            bodies.SetPosition(id, bodies.GetPosition(id) - to_jolt(by), JPH::EActivation::DontActivate);
            bodies.SetLinearVelocity(id, bodies.GetLinearVelocity(id) - faster);
        }
        if (character && character_space == &world())
        {
            character->SetPosition(character->GetPosition() - to_jolt(by));
            character->SetLinearVelocity(character->GetLinearVelocity() - faster);
        }
    }

    void PhysicsWorld::Impl::note_falls(entt::registry const& registry, f64 dt)
    {
        f64vec3 const on_owner = gravity_at(registry, world().position);
        for (size_t index = 1; index < spaces.size(); ++index)
        {
            Space& space = *spaces[index];
            if (!space.body || space.ship == cube_owner)
            {
                continue;
            }
            RigidBody const& rigid = registry.get<RigidBody>(space.ship);
            if (!rigid.outside)
            {
                // advance_cube adds what the cube falls by.
                space.fallen = pull(registry, motion(rigid).centre, on_owner) * dt;
            }
        }
    }

    void PhysicsWorld::Impl::advance_cube(entt::registry& registry, f64 dt)
    {
        Space& space = world();

        Rail          rail{.position = space.position, .velocity = space.velocity};
        f64vec3 const fallen = orbits_held ? f64vec3{0.0} : advance(registry, rail, dt);
        space.position       = rail.position;
        space.velocity       = rail.velocity;
        for (size_t index = 1; index < spaces.size(); ++index)
        {
            Space& ship = *spaces[index];
            if (!ship.body)
            {
                continue;
            }
            if (ship.ship == cube_owner)
            {
                ship.fallen = fallen;
            }
            else if (!registry.get<RigidBody>(ship.ship).outside)
            {
                ship.fallen += fallen;
            }
        }

        JPH::BodyInterface const& bodies = space.system->GetBodyInterfaceNoLock();
        JPH::BodyID const         id     = body_id(registry.get<RigidBody>(cube_owner));
        f64vec3 const             by     = from_jolt(bodies.GetCenterOfMassPosition(id));
        JPH::Vec3 const           faster = bodies.GetLinearVelocity(id);
        if (faster == JPH::Vec3::sZero() && farthest(by) < kStray)
        {
            return;
        }
        shift_cube(registry, by, faster);
        space.position += by;
        space.velocity += from_jolt_vector(faster);
    }

    void PhysicsWorld::Impl::follow_rails(entt::registry& registry, f64 dt)
    {
        JPH::BodyInterface& bodies = world().system->GetBodyInterface();
        f64 const           enter  = 0.5 * config::physics().cube.size;
        f64 const           leave  = enter + config::physics().cube.hysteresis;

        still_loose = 0;
        // By entity: the order bodies come back to Jolt in counts.
        for (entt::entity const entity : in_entity_order(registry.view<RigidBody>()))
        {
            RigidBody& rigid = registry.get<RigidBody>(entity);
            if (rigid.space != entt::null || !rigid.added || entity == cube_owner)
            {
                continue;
            }
            JPH::BodyID const id  = body_id(rigid);
            Motion            now = motion(rigid);

            if (rigid.outside)
            {
                // Its centre of mass falls, and the rest turns about that.
                f64vec3 const middle = glm::conjugate(now.rotation) * (now.centre - now.position);
                Rail          rail{.position = now.centre, .velocity = now.velocity};
                f64vec3       fallen{0.0};
                if (orbits_held)
                {
                    // Only what it moves by past the cube.
                    rail.position += (rail.velocity - world().velocity) * dt;
                }
                else
                {
                    fallen = advance(registry, rail, dt);
                }
                if (Space* const ship = find(entity))
                {
                    ship->fallen = fallen;
                }
                if (f64 const rate = glm::length(now.spin); rate > 0.0)
                {
                    rigid.rotation = glm::normalize(glm::angleAxis(rate * dt, now.spin / rate) * now.rotation);
                }
                rigid.position = rail.position - rigid.rotation * middle;
                rigid.velocity = rail.velocity;

                if (farthest(rail.position - world().position) > enter)
                {
                    continue;
                }
                rigid.outside = false;
                bodies.SetPositionAndRotation(id, to_jolt(world().to_local(rigid.position)), to_jolt(rigid.rotation),
                                              JPH::EActivation::DontActivate);
                bodies.AddBody(id, JPH::EActivation::Activate);
                bodies.SetLinearAndAngularVelocity(id, to_jolt_vector(rigid.velocity - world().velocity),
                                                   to_jolt_vector(rigid.spin));
                log::info("physics: something entered the cube");
                continue;
            }

            if (farthest(now.centre - world().position) > leave)
            {
                rigid.outside  = true;
                rigid.velocity = now.velocity;
                rigid.spin     = now.spin;
                // Which stops it, in Jolt.
                bodies.RemoveBody(id);
                log::info("physics: something left the cube");
                continue;
            }
            if (!registry.all_of<ShipFlight>(entity) && still(now.velocity) && now.spin == f64vec3{0.0})
            {
                ++still_loose;
            }
        }
    }
}
