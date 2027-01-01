#include "core/pch.hpp"

#include "physics/world_impl.hpp"

#include "config/physics.hpp"
#include "config/physics_sizes.hpp"
#include "core/log.hpp"
#include "physics/components.hpp"
#include "physics/gravity.hpp"
#include "physics/ship_flight.hpp"
#include "world/orbits.hpp"
#include "world/transform.hpp"

#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <algorithm>
#include <utility>

// The ships: a space for each, their hulls and volumes, their flight, and what
// moves between them and the world.
namespace encke::physics
{
    namespace
    {
        // As ShipStep has it.
        i32 index_of(entt::registry const& registry, entt::entity around)
        {
            return around != entt::null ? registry.get<Primary>(around).index : -1;
        }
    }

    Space* PhysicsWorld::Impl::find(entt::entity ship)
    {
        for (std::unique_ptr<Space>& space : spaces)
        {
            if (space->ship == ship)
            {
                return space.get();
            }
        }
        return nullptr;
    }

    Space& PhysicsWorld::Impl::space_of(entt::entity ship)
    {
        Space* const space = find(ship);
        return space != nullptr ? *space : world();
    }

    Space const& PhysicsWorld::Impl::containing(f64vec3 const& point, f64 radius) const
    {
        for (size_t index = 1; index < spaces.size(); ++index)
        {
            if (spaces[index]->around == world().around &&
                spaces[index]->distance(spaces[index]->to_local(point)) < radius)
            {
                return *spaces[index];
            }
        }
        return world();
    }

    Space& PhysicsWorld::Impl::containing(f64vec3 const& point, f64 radius)
    {
        return const_cast<Space&>(std::as_const(*this).containing(point, radius));
    }

    Space& PhysicsWorld::Impl::destination(f64vec3 const& point, f64 radius, Space& current)
    {
        if (!current.world() &&
            current.distance(current.to_local(point)) < radius + config::physics().ship_space_hysteresis)
        {
            return current;
        }
        for (size_t index = 1; index < spaces.size(); ++index)
        {
            Space& space = *spaces[index];
            if (&space != &current && space.around == current.around && space.distance(space.to_local(point)) < radius)
            {
                return space;
            }
        }
        return world();
    }

    void PhysicsWorld::Impl::sync(entt::registry const& registry, optional<f64> elapsed)
    {
        for (auto const [entity, ship, world_transform] : registry.view<ShipSpace const, WorldTransform const>().each())
        {
            Space* space = find(entity);
            if (space == nullptr)
            {
                auto made    = std::make_unique<Space>();
                made->ship   = entity;
                made->system = make_system(config::kShipMaxBodies);
                space        = made.get();
                spaces.push_back(std::move(made));
                log::info("physics: a ship's space, %.0f t", ship.mass / 1000.0);
            }

            // A ship with a body follows it step by step instead.
            if (space->body || (space->placed && !elapsed.has_value()))
            {
                continue;
            }
            // An update that took no step leaves the pose as it was last
            // sampled: taken now, the way the ship came since would be lost,
            // and the next velocity would be one frame's way over a whole
            // step's time, short by the frame rate over the step rate.
            if (space->placed && *elapsed <= 0.0)
            {
                continue;
            }
            space->around           = primary_of(registry, entity);
            f64vec3 const position = space->around != entt::null ? registry.get<Transform>(entity).position
                                                                 : world_transform.position;
            if (space->placed)
            {
                f64 const     dt       = *elapsed;
                f64vec3 const velocity = (position - space->position) / dt;
                space->acceleration    = (velocity - space->velocity) / dt;
                space->velocity        = velocity;

                f64quat turn = world_transform.rotation * glm::conjugate(space->rotation);
                if (turn.w < 0.0)
                {
                    turn = -turn;
                }
                f64 const angle = glm::angle(turn);
                space->spin     = angle > 1.0e-12 ? glm::axis(turn) * (angle / dt) : f64vec3{0.0};
            }
            space->position = position;
            space->rotation = world_transform.rotation;
            space->placed   = true;
            space->gravity  = space->vector_to_local(gravity_at(registry, space->position, space->around) -
                                                     space->acceleration);
        }
    }

    void PhysicsWorld::Impl::take_shapes(entt::registry& registry)
    {
        vector<entt::entity> taken;
        vector<entt::entity> waiting =
            in_entity_order(registry.view<ShipShape const, WorldTransform const>(entt::exclude<ShipShapeTaken>));
        std::ranges::stable_sort(waiting, {}, [&](entt::entity e) { return registry.get<ShipShape>(e).order; });
        for (entt::entity const entity : waiting)
        {
            ShipShape const&      piece           = registry.get<ShipShape>(entity);
            WorldTransform const& world_transform = registry.get<WorldTransform>(entity);
            Space* const          space           = find(piece.ship);
            if (space == nullptr || piece.ship == entt::null)
            {
                continue;
            }
            taken.push_back(entity);

            auto const [position, rotation] = pose_in_ship(registry, entity, piece.ship);
            f64vec3 const scale{world_transform.scale};

            if (piece.role == ShipShape::Role::Volume)
            {
                // One with no planes bounds nothing, and everything in the
                // world would be inside it.
                Volume volume = volume_from(piece.shape, piece.mesh.get(), position, rotation, scale);
                if (volume.planes.empty())
                {
                    log::warn("physics: a piece of a ship's volume has no mesh, or one with no area; left out");
                    continue;
                }
                space->volumes.push_back(std::move(volume));
                continue;
            }

            if (JPH::ShapeRefC const shape = hull_piece_shape(piece, scale); shape != nullptr)
            {
                space->hull.push_back(HullPiece{shape, position, rotation});
            }
        }
        for (entt::entity const entity : taken)
        {
            registry.emplace<ShipShapeTaken>(entity);
        }

        // The cube's owner first: the others are placed in it or outside.
        for (bool const owner : {true, false})
        {
            for (size_t index = 1; index < spaces.size(); ++index)
            {
                Space& space = *spaces[index];
                if (!space.body && !space.hull.empty() && registry.all_of<CubeOwner>(space.ship) == owner)
                {
                    make_ship_body(registry, space);
                }
            }
        }
    }

    void PhysicsWorld::Impl::make_ship_body(entt::registry& registry, Space& space)
    {
        JPH::StaticCompoundShapeSettings compound;
        for (HullPiece const& piece : space.hull)
        {
            compound.AddShape(to_jolt_vector(piece.position), to_jolt(piece.rotation), piece.shape);
        }
        JPH::ShapeSettings::ShapeResult const result = compound.Create();
        if (!result.IsValid())
        {
            log::error("physics: a ship's hull was not made: %s", result.GetError().c_str());
            space.hull.clear();
            return;
        }

        ShipSpace const&   ship  = registry.get<ShipSpace>(space.ship);
        f64 const          mass  = ship.mass;
        JPH::AABox const   box   = result.Get()->GetLocalBounds();
        f64 const          bound = std::max(glm::length(from_jolt_vector(box.mMin)),
                                            glm::length(from_jolt_vector(box.mMax)));
        JPH::BodyCreationSettings settings = dynamic_settings(registry.get<Transform>(space.ship), result.Get());
        if (mass > 0.0)
        {
            settings.mOverrideMassProperties       = JPH::EOverrideMassProperties::CalculateInertia;
            settings.mMassPropertiesOverride.mMass = static_cast<f32>(mass);
        }
        if (registry.all_of<ShipFlight>(space.ship))
        {
            // It keeps the velocity and spin it has, however slow.
            in_vacuum(settings);
        }
        entt::entity const  around = primary_of(registry, space.ship);
        encke::Motion const from   = cube() ? between(registry, around, world().around, clock) : encke::Motion{};
        settings.mLinearVelocity   = to_jolt_vector(ship.velocity + from.velocity - world().velocity);
        settings.mAngularVelocity = to_jolt_vector(registry.get<Transform>(space.ship).rotation * ship.spin);
        // It had this velocity already, as far as the gravity aboard goes.
        space.velocity = ship.velocity;
        space.hull.clear();
        if (!add_body(registry, space.ship, settings, bound))
        {
            // Without one the ship stays where its Transform puts it. Its
            // pieces are gone, so this is not tried, and logged, every frame.
            log::error("physics: a ship has no body, and will not move");
            return;
        }
        space.body        = true;
        RigidBody& rigid  = registry.get<RigidBody>(space.ship);
        f64 const  inside = 0.5 * config::physics().cube.size + config::physics().cube.hysteresis;
        if (!cube() && registry.all_of<CubeOwner>(space.ship))
        {
            begin_cube(registry, space.ship, ship.velocity);
        }
        else if (cube() && glm::length(rigid.position - world().position) > 2.0 * inside)
        {
            // As it was placed, and not by way of the cube's numbers.
            Transform const& placed  = registry.get<Transform>(space.ship);
            rigid.outside            = true;
            rigid.around             = around;
            rigid.previous_position  = placed.position;
            rigid.position           = placed.position;
            rigid.velocity           = ship.velocity;
            rigid.spin               = placed.rotation * ship.spin;
        }
        else
        {
            space.velocity += from.velocity;
        }
        space.around = rigid.around;
        log::info("physics: a ship's hull of %zu pieces, %.0f t, %.1f m from its origin at most",
                  compound.mSubShapes.size(), mass / 1000.0, bound);
    }

    void PhysicsWorld::Impl::follow_ships(entt::registry const& registry, f64 dt)
    {
        for (size_t index = 1; index < spaces.size(); ++index)
        {
            Space& space = *spaces[index];
            if (!space.body)
            {
                continue;
            }
            Motion const now = motion(registry.get<RigidBody>(space.ship));

            space.acceleration = space.placed ? (now.velocity - space.velocity) / dt : f64vec3{0.0};
            space.velocity     = now.velocity;
            space.spin         = now.spin;
            space.position     = now.position;
            space.rotation     = now.rotation;
            space.around       = registry.get<RigidBody>(space.ship).around;
            // In space, by the very pull that was in the acceleration. Gravity
            // where the ship is now would leave what it changed by in the step,
            // and things aboard would drift.
            f64vec3 const gravity = !cube() ? gravity_at(registry, space.position, space.around)
                                    : space.placed ? space.fallen / dt
                                                   : f64vec3{0.0};
            space.gravity = space.vector_to_local(gravity - space.acceleration);
            space.placed  = true;
        }
    }

    void PhysicsWorld::Impl::fly_ships(entt::registry& registry, Flight const& decide, f64 dt)
    {
        JPH::BodyLockInterfaceNoLock const& locks = world().system->GetBodyLockInterfaceNoLock();

        flown.clear();
        flying.clear();
        for (size_t index = 1; index < spaces.size(); ++index)
        {
            Space const&            space  = *spaces[index];
            ShipFlight const* const flight = registry.try_get<ShipFlight>(space.ship);
            if (!space.body || flight == nullptr)
            {
                continue;
            }
            Motion const now = motion(registry.get<RigidBody>(space.ship));
            flown.push_back(space.ship);
            flying.push_back(ShipStep{
                .id           = flight->id,
                .around       = index_of(registry, registry.get<RigidBody>(space.ship).around),
                .position     = now.position,
                .velocity     = now.velocity,
                .rotation     = now.rotation,
                .spin         = glm::conjugate(now.rotation) * now.spin,
                .acceleration = f64vec3{0.0},
                .throttle     = flight->throttle,
                .boost        = flight->boost,
                .assist       = flight->assist,
            });
        }

        if (decide)
        {
            decide(flying, steps, dt);
        }

        still_ships = 0;
        for (size_t index = 0; index < flown.size(); ++index)
        {
            ShipStep const& ship  = flying[index];
            RigidBody&      rigid = registry.get<RigidBody>(flown[index]);
            if (rigid.outside)
            {
                rigid.velocity += rigid.rotation * ship.acceleration * dt;
                rigid.spin = rigid.rotation * ship.spin;
            }
            else
            {
                JPH::BodyLockWrite lock{locks, body_id(rigid)};
                if (!lock.Succeeded())
                {
                    continue;
                }
                JPH::Body&    body     = lock.GetBody();
                f64quat const rotation = from_jolt(body.GetRotation());
                body.AddForce(to_jolt_vector(rotation * ship.acceleration) /
                              body.GetMotionProperties()->GetInverseMass());
                body.SetAngularVelocityClamped(to_jolt_vector(rotation * ship.spin));
            }

            ShipFlight& flight  = registry.get<ShipFlight>(flown[index]);
            flight.spin         = pilot_rates(ship.spin);
            flight.acceleration = ship.acceleration;
            flight.throttle     = ship.throttle;
            flight.boost        = ship.boost;
            flight.assist       = ship.assist;

            f64vec3 const none{0.0};
            if (still(ship.velocity) && ship.spin == none && ship.acceleration == none)
            {
                ++still_ships;
            }
        }
    }

    void PhysicsWorld::Impl::note_velocities(entt::registry& registry) const
    {
        for (entt::entity const ship : flown)
        {
            registry.get<ShipFlight>(ship).velocity = motion(registry.get<RigidBody>(ship)).velocity;
        }
    }

    vector<ShipStep> PhysicsWorld::ships(entt::registry const& registry) const
    {
        vector<ShipStep> found;
        for (auto const [entity, ship, transform] : registry.view<ShipSpace const, Transform const>().each())
        {
            if (ship.id == 0)
            {
                continue;
            }
            // Still loading, it is where it was put, about to set off.
            ShipStep now{
                .id           = ship.id,
                .around       = index_of(registry, primary_of(registry, entity)),
                .position     = transform.position,
                .velocity     = ship.velocity,
                .rotation     = transform.rotation,
                .spin         = ship.spin,
                .acceleration = f64vec3{0.0},
                .throttle     = 0.0,
                .boost        = false,
                .assist       = true,
            };
            RigidBody const* const rigid = registry.try_get<RigidBody>(entity);
            if (rigid != nullptr && impl_)
            {
                Impl::Motion const moving = impl_->motion(*rigid);
                now.around                = index_of(registry, rigid->around);
                now.position              = moving.position;
                now.velocity              = moving.velocity;
                now.rotation              = moving.rotation;
                now.spin                  = glm::conjugate(moving.rotation) * moving.spin;
            }
            if (ShipFlight const* const flight = registry.try_get<ShipFlight>(entity))
            {
                now.throttle = flight->throttle;
                now.boost    = flight->boost;
                now.assist   = flight->assist;
            }
            found.push_back(now);
        }
        std::ranges::sort(found, {}, &ShipStep::id);
        return found;
    }

    void PhysicsWorld::Impl::move_body(entt::registry const& registry, RigidBody& rigid, Transform& transform,
                                       Space& from, Space& to) const
    {
        JPH::BodyID const         id = body_id(rigid);
        JPH::BodyCreationSettings settings;
        {
            JPH::BodyLockRead const lock{from.system->GetBodyLockInterfaceNoLock(), id};
            if (!lock.Succeeded())
            {
                return;
            }
            settings = lock.GetBody().GetBodyCreationSettings();
        }

        // Out of a ship that goes about another body than the cube does.
        encke::Motion const apart =
            from.around == to.around ? encke::Motion{} : between(registry, from.around, to.around, clock);

        f64vec3 const here  = from.to_world(from_jolt(settings.mPosition));
        f64vec3 const point = here + apart.position;
        f64quat const turn  = from.rotation * from_jolt(settings.mRotation);
        f64vec3 const velocity =
            from.vector_to_world(from_jolt_vector(settings.mLinearVelocity)) + from.carried(here) + apart.velocity;
        f64vec3 const spin = from.vector_to_world(from_jolt_vector(settings.mAngularVelocity)) + from.spin;

        settings.mPosition        = to_jolt(to.to_local(point));
        settings.mRotation        = to_jolt(glm::conjugate(to.rotation) * turn);
        settings.mLinearVelocity  = to_jolt_vector(to.vector_to_local(velocity - to.carried(point)));
        settings.mAngularVelocity = to_jolt_vector(to.vector_to_local(spin - to.spin));
        if (cube())
        {
            // Out into vacuum, or into the air aboard.
            if (to.world())
            {
                in_vacuum(settings);
            }
            else
            {
                JPH::BodyCreationSettings const usual;
                settings.mLinearDamping     = usual.mLinearDamping;
                settings.mAngularDamping    = usual.mAngularDamping;
                settings.mMaxLinearVelocity = usual.mMaxLinearVelocity;
                settings.mAllowSleeping     = usual.mAllowSleeping;
            }
        }

        JPH::BodyID const moved = to.system->GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::Activate);
        if (moved.IsInvalid())
        {
            log::error("physics: out of bodies; one stays where it was");
            return;
        }
        JPH::BodyInterface& source = from.system->GetBodyInterface();
        source.RemoveBody(id);
        source.DestroyBody(id);

        // A RigidBody's place is in the world unless it is aboard.
        auto const carry = [&](f64vec3 const& p) {
            f64vec3 const in_world = (from.world() ? p : from.to_world(p)) + apart.position;
            return to.world() ? in_world : to.to_local(in_world);
        };
        auto const rotate = [&](f64quat const& q) { return glm::conjugate(to.rotation) * (from.rotation * q); };
        rigid.previous_position = carry(rigid.previous_position);
        rigid.position          = carry(rigid.position);
        rigid.previous_rotation = rotate(rigid.previous_rotation);
        rigid.rotation          = rotate(rigid.rotation);
        rigid.body              = moved.GetIndexAndSequenceNumber();
        rigid.space             = to.ship;
        rigid.around            = to.around;
        transform.parent        = to.world() ? to.around : to.ship;

        log::info("physics: a body moved into %s", to.world() ? "the world" : "a ship");
    }

    void PhysicsWorld::Impl::transfer(entt::registry& registry)
    {
        if (spaces.size() < 2)
        {
            return;
        }
        // Bodies by their bounding sphere; a ship itself stays in the world.
        for (auto const [entity, rigid, transform] :
             registry.view<RigidBody, Transform>(entt::exclude<ShipSpace>).each())
        {
            if (!rigid.added || rigid.outside)
            {
                continue;
            }
            Space&        from  = space_of(rigid.space);
            f64vec3 const place = from.world() ? rigid.position : from.to_world(rigid.position);
            Space&        to    = destination(place, rigid.bound, from);
            if (&to != &from)
            {
                move_body(registry, rigid, transform, from, to);
            }
        }

        // The character by its capsule's middle and radius.
        if (character && !character_held)
        {
            config::Physics::Character const& body = config::physics().character;

            f64vec3 const middle = feet() + character_space->vector_to_world(character_up) * (0.5 * body.height);
            Space& to = destination(middle, body.radius, *character_space);
            if (&to != character_space)
            {
                move_character(to);
            }
        }
    }
}
