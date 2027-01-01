#include "core/pch.hpp"

#include "physics/world_impl.hpp"

#include "config/physics.hpp"
#include "core/log.hpp"
#include "physics/gravity.hpp"

#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>

#include <algorithm>

#include <glm/gtx/quaternion.hpp>

// The walking character: Jolt's CharacterVirtual, in the world or aboard.
namespace encke::physics
{
    namespace
    {
        config::Physics::Character const& tuning()
        {
            return config::physics().character;
        }

        // The capsule standing on its feet: Jolt's capsule is centred and
        // along +Y, so it is lifted half its height, which puts the
        // character's position at its feet.
        JPH::ShapeRefC character_shape()
        {
            auto const radius = static_cast<f32>(tuning().radius);
            auto const half   = static_cast<f32>(0.5 * tuning().height);
            JPH::RotatedTranslatedShapeSettings const settings{
                JPH::Vec3{0.0f, half, 0.0f}, JPH::Quat::sIdentity(), new JPH::CapsuleShape{half - radius, radius}};
            return settings.Create().Get();
        }

        // A turn taking +Y to `up`, for the capsule to stand along it.
        f64quat upright(f64vec3 const& up)
        {
            return glm::rotation(f64vec3{0.0, 1.0, 0.0}, up);
        }
    }

    f64vec3 PhysicsWorld::Impl::feet() const
    {
        return character ? character_space->to_world(from_jolt(character->GetPosition())) : f64vec3{0.0};
    }

    void PhysicsWorld::Impl::make_character(Space& space, f64vec3 const& feet_local, f64vec3 const& up_local)
    {
        character    = nullptr;
        character_up = up_local;

        JPH::CharacterVirtualSettings settings;
        settings.mShape          = character_shape();
        settings.mInnerBodyShape = settings.mShape;
        settings.mInnerBodyLayer = kMoving;
        settings.mMaxSlopeAngle  = JPH::DegreesToRadians(static_cast<f32>(tuning().max_slope_degrees));
        settings.mMass           = static_cast<f32>(tuning().mass);
        settings.mUp             = to_jolt_vector(up_local);
        // Contacts count as ground only on the bottom hemisphere, not the
        // capsule's side.
        settings.mSupportingVolume = JPH::Plane{JPH::Vec3::sAxisY(), -static_cast<f32>(tuning().radius)};

        character       = new JPH::CharacterVirtual{&settings, to_jolt(feet_local), to_jolt(upright(up_local)), 0,
                                                    space.system.get()};
        character_space = &space;
    }

    void PhysicsWorld::Impl::step_character(entt::registry const& registry, f32 dt)
    {
        Space& space = *character_space;

        f64vec3 const on_owner = cube() ? gravity_at(registry, world().position, world().around) : f64vec3{0.0};
        f64vec3 const g        = space.world() ? pull(registry, feet(), on_owner) : space.gravity;
        f64vec3 const up = glm::length(g) > 0.0 ? -glm::normalize(g) : character_up;
        character_up     = up;

        JPH::Vec3 const up_j = to_jolt_vector(up);
        character->SetUp(up_j);
        character->SetRotation(to_jolt(upright(up)));
        character->UpdateGroundVelocity();

        JPH::Vec3 const velocity = character->GetLinearVelocity();
        JPH::Vec3 const vertical = up_j * velocity.Dot(up_j);
        JPH::Vec3 const ground_velocity = character->GetGroundVelocity();

        f64vec3 const   asked  = space.vector_to_local(character_input.move);
        f64vec3 const   move   = asked - up * glm::dot(asked, up);
        JPH::Vec3 const wanted = to_jolt_vector(move);

        bool const toward_ground = velocity.Dot(up_j) - ground_velocity.Dot(up_j) < 0.1f;
        bool const standing      = character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround &&
                              !character->IsSlopeTooSteep(character->GetGroundNormal()) && toward_ground;

        JPH::Vec3 next;
        if (standing)
        {
            f32 const ease = std::min(1.0f, dt * static_cast<f32>(tuning().ground_response));
            character_across += (wanted - character_across) * ease;
            if (glm::length(move) == 0.0 &&
                character_across.Length() < static_cast<f32>(tuning().stop_speed))
            {
                character_across = JPH::Vec3::sZero();
            }
            next = ground_velocity + character_across;
            if (character_input.jump)
            {
                next += up_j * static_cast<f32>(tuning().jump_speed);
            }
        }
        else
        {
            f32 const ease   = std::min(1.0f, dt * static_cast<f32>(tuning().air_response));
            character_across = velocity - vertical;
            character_across += (wanted - character_across) * ease;
            next = vertical + character_across;
        }

        // Standing on walkable ground, no gravity: along a slope it slid
        // the character downhill whenever it stopped, and even pulled
        // along the ground's normal it crept, by the few millimetres a
        // second the contact solver left of the sideways part. The
        // step-down in ExtendedUpdate keeps it on the ground instead.
        JPH::Vec3 const gravity = to_jolt_vector(g);
        character->SetLinearVelocity(standing ? next : next + gravity * dt);

        JPH::CharacterVirtual::ExtendedUpdateSettings update;
        update.mStickToFloorStepDown = -up_j * static_cast<f32>(tuning().step_down);
        update.mWalkStairsStepUp     = up_j * static_cast<f32>(tuning().step_up);

        JPH::IgnoreSingleBodyFilter const self{character->GetInnerBodyID()};
        character->ExtendedUpdate(dt, gravity, update, space.system->GetDefaultBroadPhaseLayerFilter(kMoving),
                                  space.system->GetDefaultLayerFilter(kMoving), self, {}, *temp);

        character_previous = character_feet;
        character_feet     = feet();
    }

    void PhysicsWorld::Impl::move_character(Space& to)
    {
        Space const&  from     = *character_space;
        f64vec3 const point    = feet();
        f64vec3 const velocity = from.vector_to_world(from_jolt_vector(character->GetLinearVelocity())) +
                                 from.carried(point);
        f64vec3 const across   = from.vector_to_world(from_jolt_vector(character_across));
        f64vec3 const up       = from.vector_to_world(character_up);

        make_character(to, to.to_local(point), to.vector_to_local(up));
        character->SetLinearVelocity(to_jolt_vector(to.vector_to_local(velocity - to.carried(point))));
        character_across = to_jolt_vector(to.vector_to_local(across));

        log::info("physics: the character moved into %s", to.world() ? "the world" : "a ship");
    }

    void PhysicsWorld::add_character(entt::registry const& registry, f64vec3 const& feet)
    {
        remove_character();
        impl_->sync(registry, nullopt);

        // By its feet, which may stand on a volume's bottom face.
        Space&        space = impl_->containing(feet, tuning().radius);
        f64vec3 const g =
            space.world() ? gravity_at(registry, feet, space.around) : space.vector_to_world(space.gravity);
        impl_->make_character(space, space.to_local(feet), space.vector_to_local(up_from(g)));

        impl_->character_held     = true;
        impl_->character_input    = {};
        impl_->character_across   = JPH::Vec3::sZero();
        impl_->character_feet     = feet;
        impl_->character_previous = feet;
    }

    void PhysicsWorld::remove_character()
    {
        impl_->character       = nullptr;
        impl_->character_space = nullptr;
    }

    bool PhysicsWorld::has_character() const
    {
        return impl_ && impl_->character;
    }

    void PhysicsWorld::teleport_character(f64vec3 const& feet)
    {
        if (!impl_->character)
        {
            return;
        }
        Space& space = impl_->containing(feet, tuning().radius);
        if (&space != impl_->character_space)
        {
            f64vec3 const up = impl_->character_space->vector_to_world(impl_->character_up);
            impl_->make_character(space, space.to_local(feet), space.vector_to_local(up));
        }
        else
        {
            impl_->character->SetPosition(to_jolt(space.to_local(feet)));
        }
        impl_->character->SetLinearVelocity(JPH::Vec3::sZero());
        impl_->character_across   = JPH::Vec3::sZero();
        impl_->character_feet     = feet;
        impl_->character_previous = feet;
    }

    void PhysicsWorld::set_character_input(CharacterInput const& input)
    {
        impl_->character_input = input;
    }

    optional<CharacterState> PhysicsWorld::character() const
    {
        if (!impl_ || !impl_->character)
        {
            return nullopt;
        }
        JPH::CharacterVirtual const& character = *impl_->character;
        Space const&                 space     = *impl_->character_space;
        f64vec3 const                feet      = glm::mix(impl_->character_previous, impl_->character_feet, impl_->alpha);
        return CharacterState{
            .feet      = feet,
            .up        = space.vector_to_world(impl_->character_up),
            .velocity  = space.vector_to_world(from_jolt_vector(character.GetLinearVelocity())) + space.carried(feet),
            .on_ground = character.GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround,
            .held      = impl_->character_held,
        };
    }

    f64vec3 PhysicsWorld::up_at(entt::registry const& registry, f64vec3 const& point) const
    {
        Space const& space = impl_->containing(point, tuning().radius);
        return up_from(space.world() ? gravity_at(registry, point, space.around)
                                     : space.vector_to_world(space.gravity));
    }

    bool PhysicsWorld::character_aboard() const
    {
        return impl_ && impl_->character && !impl_->character_space->world();
    }
}
