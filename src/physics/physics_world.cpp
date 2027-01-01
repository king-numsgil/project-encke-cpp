#include "core/pch.hpp"

#include "physics/world_impl.hpp"

#include "config/physics.hpp"
#include "config/physics_sizes.hpp"
#include "core/log.hpp"
#include "physics/components.hpp"
#include "physics/gravity.hpp"
#include "platform/thread.hpp"
#include "platform/worker_pool.hpp"
#include "world/orbits.hpp"
#include "world/transform.hpp"

#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>

#if ENCKE_USE_MIMALLOC
#   include <mimalloc.h>
#endif

// Starting Jolt, adding bodies, and the step.
namespace encke::physics
{
    namespace
    {
        // Jolt's allocations go where everything else's do.
        void install_allocator()
        {
#if ENCKE_USE_MIMALLOC
            JPH::Allocate        = [](size_t size) { return mi_malloc(size); };
            JPH::Reallocate      = [](void* block, size_t, size_t size) { return mi_realloc(block, size); };
            JPH::Free            = [](void* block) { mi_free(block); };
            JPH::AlignedAllocate = [](size_t size, size_t alignment) { return mi_malloc_aligned(size, alignment); };
            JPH::AlignedFree     = [](void* block) { mi_free(block); };
#else
            JPH::RegisterDefaultAllocator();
#endif
        }
    }

    PhysicsWorld::Impl::~Impl()
    {
        if (!live)
        {
            return;
        }
        // It removes its inner body from its system as it goes.
        character = nullptr;
        spaces.clear();
        jobs.reset();
        temp.reset();
        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance = nullptr;
    }

    std::unique_ptr<JPH::PhysicsSystem> PhysicsWorld::Impl::make_system(u32 max_bodies)
    {
        auto system = std::make_unique<JPH::PhysicsSystem>();
        system->Init(max_bodies, 0, config::kMaxBodyPairs, config::kMaxContacts, broad_phase, *broad_filter,
                     object_filter);
        // The world's gravity is each body's, applied as a force before
        // every step; a ship's is set on its system then.
        system->SetGravity(JPH::Vec3::sZero());
        return system;
    }

    u32 PhysicsWorld::Impl::awake_bodies() const
    {
        u32 awake = 0;
        for (std::unique_ptr<Space> const& space : spaces)
        {
            awake += space->system->GetNumActiveBodies(JPH::EBodyType::RigidBody);
        }
        if (character && character_space->system->GetBodyInterfaceNoLock().IsActive(character->GetInnerBodyID()))
        {
            --awake;
        }
        return awake - std::min(awake, still_ships + still_loose);
    }

    JPH::BodyCreationSettings PhysicsWorld::Impl::dynamic_settings(Transform const& transform,
                                                                   JPH::ShapeRefC const& shape)
    {
        JPH::BodyCreationSettings settings{shape, to_jolt(transform.position), to_jolt(transform.rotation),
                                           JPH::EMotionType::Dynamic, kMoving};
        // Swept, not only tested where each step ends. A body that moves
        // more than half its size in a step can otherwise pass a
        // one-sided terrain triangle between two steps: a half-metre box
        // dropped from 60 m went straight through the ground.
        settings.mMotionQuality = JPH::EMotionQuality::LinearCast;
        return settings;
    }

    void PhysicsWorld::Impl::add(entt::registry& registry, entt::entity entity, JPH::ShapeRefC const& shape, f64 bound)
    {
        add_body(registry, entity, dynamic_settings(registry.get<Transform>(entity), shape), bound);
    }

    bool PhysicsWorld::Impl::add_body(entt::registry& registry, entt::entity entity,
                                      JPH::BodyCreationSettings const& settings, f64 bound)
    {
        // In the cube's numbers, if it was placed from another body.
        Transform const&   transform = registry.get<Transform>(entity);
        entt::entity const given     = primary_of(registry, entity);
        entt::entity const around    = cube() ? world().around : given;
        f64vec3 const      shift    = given == around ? f64vec3{0.0} : between(registry, given, around, clock).position;
        f64vec3 const      position = transform.position + shift;

        JPH::BodyCreationSettings placed = settings;
        placed.mPosition                 = to_jolt(world().to_local(from_jolt(settings.mPosition) + shift));
        if (cube())
        {
            in_vacuum(placed);
        }
        JPH::Body* const body = world().system->GetBodyInterface().CreateBody(placed);
        if (body == nullptr)
        {
            log::error("physics: out of bodies");
            return false;
        }

        registry.emplace<RigidBody>(entity, RigidBody{
                                                .body              = body->GetID().GetIndexAndSequenceNumber(),
                                                .previous_position = position,
                                                .position          = position,
                                                .previous_rotation = transform.rotation,
                                                .rotation          = transform.rotation,
                                                .bound             = bound,
                                                .added             = false,
                                                .space             = entt::null,
                                                .around            = around,
                                                .outside          = false,
                                                .velocity          = f64vec3{0.0},
                                                .spin              = f64vec3{0.0},
                                            });
        ++held;
        return true;
    }

    void PhysicsWorld::Impl::step(entt::registry& registry, Flight const& decide)
    {
        f32 const dt = static_cast<f32>(1.0 / config::physics().step_hz);

        follow_ships(registry, static_cast<f64>(dt));
        transfer(registry);
        fly_ships(registry, decide, static_cast<f64>(dt));

        // Each awake body in the world gets its own gravity, as a force
        // for this step. In the cube that is what differs from its owner's,
        // which gets none.
        f64vec3 const on_owner = cube() ? gravity_at(registry, world().position, world().around) : f64vec3{0.0};
        JPH::BodyID const   owner    = cube() ? body_id(registry.get<RigidBody>(cube_owner)) : JPH::BodyID{};
        JPH::PhysicsSystem& system   = *world().system;
        JPH::BodyIDVector   active;
        system.GetActiveBodies(JPH::EBodyType::RigidBody, active);
        JPH::BodyLockInterfaceNoLock const& locks = system.GetBodyLockInterfaceNoLock();
        for (JPH::BodyID const id : active)
        {
            JPH::BodyLockWrite lock{locks, id};
            if (id == owner || !lock.Succeeded())
            {
                continue;
            }
            // The character's inner body is kinematic: moved, not pulled.
            JPH::Body& body = lock.GetBody();
            if (!body.IsDynamic())
            {
                continue;
            }
            f32 const inverse_mass = body.GetMotionProperties()->GetInverseMass();
            if (inverse_mass <= 0.0f)
            {
                continue;
            }
            f64vec3 const g = pull(registry, world().to_world(from_jolt(body.GetCenterOfMassPosition())), on_owner);
            body.AddForce(JPH::Vec3{static_cast<f32>(g.x), static_cast<f32>(g.y), static_cast<f32>(g.z)} /
                          inverse_mass);
        }

        if (cube())
        {
            note_falls(registry, static_cast<f64>(dt));
        }

        // A ship's is one vector in its frame, the same for everything
        // aboard.
        for (size_t index = 1; index < spaces.size(); ++index)
        {
            spaces[index]->system->SetGravity(to_jolt_vector(spaces[index]->gravity));
        }

        if (character && !character_held)
        {
            step_character(registry, dt);
        }

        for (std::unique_ptr<Space> const& space : spaces)
        {
            space->system->Update(dt, 1, temp.get(), jobs.get());
        }
        ++steps;
        clock_before = clock;
        if (cube())
        {
            clock += orbits_held ? 0.0 : static_cast<f64>(dt);
            advance_cube(registry, static_cast<f64>(dt));
        }

        // Every body, not only the awake ones: one that fell asleep in
        // this step moved in it too.
        for (auto const [entity, rigid] : registry.view<RigidBody>().each())
        {
            rigid.previous_position = rigid.position;
            rigid.previous_rotation = rigid.rotation;
            if (rigid.added && !rigid.outside)
            {
                Space const&              space  = space_of(rigid.space);
                JPH::BodyInterface const& bodies = space.system->GetBodyInterfaceNoLock();
                JPH::RVec3                position;
                JPH::Quat                 rotation;
                bodies.GetPositionAndRotation(body_id(rigid), position, rotation);
                rigid.position = space.world() ? space.to_world(from_jolt(position)) : from_jolt(position);
                rigid.rotation = from_jolt(rotation);
            }
        }
        if (cube())
        {
            cross_spheres(registry);
            follow_rails(registry, static_cast<f64>(dt));
        }
        note_velocities(registry);
    }

    PhysicsWorld::PhysicsWorld() = default;

    PhysicsWorld::~PhysicsWorld() = default;

    void PhysicsWorld::init(u32 threads, u32 collision_lod)
    {
        // Before anything of Jolt's exists, the Impl's tables included: they
        // allocate through these.
        install_allocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
        impl_       = std::make_unique<Impl>();
        impl_->live    = true;
        impl_->threads = threads;
        impl_->ground.set_lod(collision_lod);

        impl_->broad_phase.MapObjectToBroadPhaseLayer(kStatic, JPH::BroadPhaseLayer{0});
        impl_->broad_phase.MapObjectToBroadPhaseLayer(kMoving, JPH::BroadPhaseLayer{1});
        impl_->object_filter.EnableCollision(kStatic, kMoving);
        impl_->object_filter.EnableCollision(kMoving, kMoving);
        impl_->broad_filter = std::make_unique<JPH::ObjectVsBroadPhaseLayerFilterTable>(
            impl_->broad_phase, kLayerCount, impl_->object_filter, kLayerCount);

        auto world    = std::make_unique<Space>();
        world->system = impl_->make_system(config::kMaxBodies);
        world->placed = true;
        impl_->spaces.push_back(std::move(world));

        impl_->temp = std::make_unique<JPH::TempAllocatorImpl>(config::kPhysicsTempBytes);
        impl_->jobs = std::make_unique<JPH::JobSystemThreadPool>();
        impl_->jobs->SetThreadInitFunction([](int index) {
            set_current_thread_name("physics" + std::to_string(index));
        });
        impl_->jobs->Init(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, static_cast<int>(threads));

        log::info("physics: Jolt, %u threads of its own and the main thread, %.0f Hz, collision at LOD %u",
                  threads, config::physics().step_hz, collision_lod);
    }

    void PhysicsWorld::add_box(entt::registry& registry, entt::entity entity)
    {
        f32vec3 const half = registry.get<Transform>(entity).scale * 0.5f;
        impl_->add(registry, entity, box_shape(half), static_cast<f64>(glm::length(half)));
    }

    void PhysicsWorld::add_sphere(entt::registry& registry, entt::entity entity)
    {
        f32 const radius = registry.get<Transform>(entity).scale.x * 0.5f;
        impl_->add(registry, entity, new JPH::SphereShape{radius}, static_cast<f64>(radius));
    }

    void PhysicsWorld::rebuild(entt::registry& registry, WorkerPool& pool)
    {
        if (!impl_)
        {
            return;
        }

        // A chunk's job holds the ground and its samplers; its completion
        // counts it built.
        while (impl_->ground.building() > 0)
        {
            pool.drain();
            SDL_DelayNS(1'000'000);
        }

        u32 const threads = impl_->threads;
        u32 const lod     = impl_->ground.lod();
        impl_.reset();
        registry.clear<RigidBody>();
        registry.clear<StaticBody>();
        registry.clear<ShipShapeTaken>();
        init(threads, lod);
    }

    void PhysicsWorld::add_static_colliders(entt::registry& registry)
    {
        if (!impl_)
        {
            return;
        }
        impl_->sync(registry, nullopt);

        // Marked after the view is done with, since marking changes a pool
        // the view excludes.
        vector<entt::entity> made;
        u32                  bodies = 0;
        u32                  failed = 0;
        vector<entt::entity> waiting =
            in_entity_order(registry.view<StaticCollider const, WorldTransform const>(entt::exclude<StaticBody>));
        std::ranges::stable_sort(waiting, {},
                                 [&](entt::entity e) { return registry.get<StaticCollider>(e).order; });
        for (entt::entity const entity : waiting)
        {
            StaticCollider const& collider = registry.get<StaticCollider>(entity);
            WorldTransform const& world    = registry.get<WorldTransform>(entity);
            made.push_back(entity);
            JPH::ShapeRefC const shape = impl_->static_shapes.shape(collider, world.scale);
            if (shape == nullptr)
            {
                ++failed;
                continue;
            }

            // In a ship's frame, composed down from the ship, so it does not
            // depend on where the ship's body stood when the part arrived.
            auto const add = [&](Space& space) {
                f64vec3 position = world.position;
                f64quat rotation = world.rotation;
                if (!space.world())
                {
                    Pose const pose = pose_in_ship(registry, entity, space.ship);
                    position        = pose.position;
                    rotation        = pose.rotation;
                }
                JPH::BodyCreationSettings settings{shape, to_jolt(position), to_jolt(rotation),
                                                   JPH::EMotionType::Static, kStatic};
                settings.mUserData = kStaticProp;
                space.system->GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::DontActivate);
                ++bodies;
            };

            if (collider.world && impl_->cube())
            {
                log::warn("physics: a collider is fixed in the world, and in space there is nothing to fix it to");
            }
            else if (collider.world)
            {
                add(impl_->world());
            }
            if (collider.space != entt::null)
            {
                if (Space* const space = impl_->find(collider.space))
                {
                    add(*space);
                }
                else
                {
                    log::warn("physics: a collider names a ship with no ShipSpace");
                }
            }
        }

        for (entt::entity const entity : made)
        {
            registry.emplace<StaticBody>(entity);
        }
        if (!made.empty())
        {
            log::info("physics: %zu static colliders as %u bodies, %u of them without a shape", made.size(), bodies,
                      failed);
        }

        impl_->take_shapes(registry);
    }

    void PhysicsWorld::update(entt::registry& registry, WorkerPool& pool, f64 seconds, bool fixed_frame)
    {
        if (!impl_)
        {
            return;
        }

        impl_->orbits_held = hold_orbits_;

        f64 const           margin    = config::physics().collision_margin;
        CollisionGround&    collision = impl_->ground;
        JPH::BodyInterface& bodies    = impl_->world().system->GetBodyInterface();

        impl_->sync(registry, static_cast<f64>(impl_->last_steps) / config::physics().step_hz);
        collision.add_built(bodies);

        // The ground every held or moving body in the world will touch is
        // built; asleep, a body stays where it is, over ground already
        // built. Every body, asleep or not, keeps the ground around it, out
        // to twice the margin it is built to, so a body resting near a
        // chunk's edge does not make the chunks past it come and go. Aboard
        // a ship there is no terrain to build.
        vector<Ground> const all     = grounds(registry);
        bool                 waiting = false;
        for (auto const [entity, rigid] : registry.view<RigidBody>().each())
        {
            if (rigid.space != entt::null)
            {
                continue;
            }
            Ground const* const ground = nearest_ground(all, rigid.position);
            if (ground == nullptr)
            {
                continue;
            }
            if (!rigid.added || bodies.IsActive(body_id(rigid)))
            {
                waiting |= !collision.ensure(*ground, rigid.position, rigid.bound + margin,
                                             impl_->steps, pool);
            }
            collision.keep(*ground, rigid.position, rigid.bound + 2.0 * margin, impl_->steps);
        }

        // The character's ground, as a moving body's: always, since what it
        // is asked can move it at any step.
        if (impl_->character && impl_->character_space->world())
        {
            f64vec3 const       feet   = impl_->feet();
            f64 const           bound  = config::physics().character.height;
            if (Ground const* const ground = nearest_ground(all, feet))
            {
                waiting |= !collision.ensure(*ground, feet, bound + margin, impl_->steps, pool);
                collision.keep(*ground, feet, bound + 2.0 * margin, impl_->steps);
            }
        }

        f64 alpha = 1.0;
        u32 taken = 0;
        if (!waiting)
        {
            if (impl_->character && impl_->character_held)
            {
                impl_->character_held     = false;
                impl_->character_feet     = impl_->feet();
                impl_->character_previous = impl_->character_feet;
            }

            for (auto const [entity, rigid] : registry.view<RigidBody>().each())
            {
                if (!rigid.added)
                {
                    if (!rigid.outside)
                    {
                        bodies.AddBody(body_id(rigid), JPH::EActivation::Activate);
                    }
                    rigid.added = true;
                    --impl_->held;
                    ++impl_->dynamic;
                }
            }

            f64 const period = 1.0 / config::physics().step_hz;
            u32       steps  = 1;
            if (!fixed_frame)
            {
                impl_->accumulator += seconds;
                steps = static_cast<u32>(impl_->accumulator / period);
                impl_->accumulator -= static_cast<f64>(steps) * period;
                if (steps > config::physics().max_steps)
                {
                    steps              = config::physics().max_steps;
                    impl_->accumulator = 0.0;
                }
                alpha = impl_->accumulator / period;
            }

            for (u32 step = 0; step < steps; ++step)
            {
                impl_->step(registry, flight_);
            }
            taken = steps;
            collision.evict(bodies, impl_->steps);
        }
        else
        {
            // Time spent waiting for ground is not simulated later.
            impl_->accumulator = 0.0;
        }
        impl_->alpha      = alpha;
        impl_->last_steps = taken;

        // In the frame of the space each body is in, which is its parent's. The
        // planets as far between the last two steps as everything else.
        place_primaries(registry, glm::mix(impl_->clock_before, impl_->clock, alpha));
        for (auto const [entity, rigid, transform] : registry.view<RigidBody, Transform>().each())
        {
            if (!rigid.added)
            {
                continue;
            }
            if (rigid.space == entt::null && rigid.around != entt::null)
            {
                transform.parent = rigid.around;
            }
            transform.position = glm::mix(rigid.previous_position, rigid.position, alpha);
            transform.rotation = glm::slerp(rigid.previous_rotation, rigid.rotation, alpha);
        }
    }

    bool PhysicsWorld::idle() const
    {
        if (!impl_)
        {
            return true;
        }

        // Standing: on the ground, asked nothing, and stopped dead along it
        // (kStopSpeed). Below that speed it was still creeping, by
        // micrometres a step, so a capture's eye depended on how many frames
        // the terrain and the assets took to settle. The fall into the
        // ground each step is not motion.
        bool standing = true;
        if (impl_->character)
        {
            standing = !impl_->character_held &&
                       impl_->character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround &&
                       glm::length(impl_->character_input.move) == 0.0 && !impl_->character_input.jump &&
                       impl_->character_across.IsNearZero(0.0f);
        }

        bool const going = impl_->cube() && !impl_->orbits_held && impl_->world().velocity != f64vec3{0.0};

        return standing && !going && impl_->held == 0 &&impl_->ground.building() == 0 && impl_->awake_bodies() == 0;
    }

    u32 PhysicsWorld::bodies() const
    {
        return impl_ ? impl_->dynamic + impl_->held : 0;
    }

    u32 PhysicsWorld::awake() const
    {
        return impl_ ? impl_->awake_bodies() : 0;
    }

    u64 PhysicsWorld::steps() const
    {
        return impl_ ? impl_->steps : 0;
    }

    f64 PhysicsWorld::clock() const
    {
        return impl_ ? impl_->clock : 0.0;
    }

    u32 PhysicsWorld::collision_chunks() const
    {
        return impl_ ? static_cast<u32>(impl_->ground.size()) : 0;
    }

    u32 PhysicsWorld::ship_spaces() const
    {
        return impl_ ? static_cast<u32>(impl_->spaces.size() - 1) : 0;
    }
}
