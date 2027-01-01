#pragma once

#include "physics/collider_shapes.hpp"
#include "physics/collision_ground.hpp"
#include "physics/components.hpp"
#include "physics/jolt.hpp"
#include "physics/physics_world.hpp"
#include "physics/ship_flight.hpp"
#include "physics/space.hpp"

#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>

#include <memory>

namespace encke
{
    struct Transform;
}

namespace encke::physics
{
    inline JPH::BodyID body_id(RigidBody const& body)
    {
        return JPH::BodyID{body.body};
    }

    // What PhysicsWorld holds, private to src/physics. Its functions are
    // spread by subject: physics_world.cpp starts, steps and adds bodies,
    // cube.cpp has what falls in space, ship_spaces.cpp the ships and what
    // crosses into them, and character.cpp the walking character.
    struct PhysicsWorld::Impl
    {
        // How a body in the world's space moves, from its RigidBody::around.
        // encke::Motion is that of a body's centre about another.
        struct Motion
        {
            f64vec3 position{0.0};   // its origin
            f64vec3 centre{0.0};     // its centre of mass, whose velocity it is
            f64vec3 velocity{0.0};
            f64quat rotation{1.0, 0.0, 0.0, 0.0};
            f64vec3 spin{0.0};
        };

        bool live = false;

        // Shared by every space's system: they are fixed tables, and the
        // spaces step one after another, never at once.
        JPH::BroadPhaseLayerInterfaceTable                       broad_phase{kLayerCount, kLayerCount};
        JPH::ObjectLayerPairFilterTable                          object_filter{kLayerCount};
        std::unique_ptr<JPH::ObjectVsBroadPhaseLayerFilterTable> broad_filter;
        std::unique_ptr<JPH::TempAllocatorImpl>                  temp;
        std::unique_ptr<JPH::JobSystemThreadPool>                jobs;

        // The world's first, then ships' in the order they were found, which
        // is the order they step in.
        vector<std::unique_ptr<Space>> spaces;

        CollisionGround ground;
        ColliderShapes  static_shapes;

        u32 threads     = 0;
        f64 accumulator = 0.0;
        u32 held        = 0;
        u32 dynamic     = 0;
        u64 steps       = 0;

        // Flown ships that stood dead still, asked nothing, at the last step,
        // and what else did in the cube. They never sleep, but do not keep the
        // world from being idle.
        u32 still_ships = 0;
        u32 still_loose = 0;

        // The ship whose cube the world's space is: its centre of mass is the
        // middle, and world()'s position and velocity are its rail's. Null
        // while the world's frame stands still.
        entt::entity cube_owner = entt::null;

        // PhysicsWorld::hold_orbits, as of the last update.
        bool orbits_held = false;

        // The time that the planets go by, seconds: how long things have gone
        // along their rails. As it is, and as it was before the last step.
        f64 clock        = 0.0;
        f64 clock_before = 0.0;

        // Scratch for fly_ships(): the ships being decided on, and each one's
        // entity.
        vector<ShipStep>     flying;
        vector<entt::entity> flown;

        // Steps the last update took, which the ships' poses moved across.
        u32 last_steps = 0;

        // The walking character, if there is one, in `character_space`: its
        // up and its velocity along the ground in that space's frame, which
        // eases toward what is asked, and its feet at the last two steps in
        // the world, for the camera to go between as bodies' Transforms do.
        JPH::Ref<JPH::CharacterVirtual> character;
        Space*                          character_space = nullptr;
        bool                            character_held  = true;
        CharacterInput                  character_input;
        f64vec3                         character_previous{0.0};
        f64vec3                         character_feet{0.0};
        f64vec3                         character_up{0.0, 1.0, 0.0};
        JPH::Vec3                       character_across = JPH::Vec3::sZero();
        f64                             alpha = 1.0;

        ~Impl();

        Space&       world() { return *spaces.front(); }
        Space const& world() const { return *spaces.front(); }

        // -- physics_world.cpp --

        std::unique_ptr<JPH::PhysicsSystem> make_system(u32 max_bodies);

        // A dynamic body of `shape` at a Transform's pose.
        static JPH::BodyCreationSettings dynamic_settings(Transform const& transform, JPH::ShapeRefC const& shape);

        // A dynamic body on `entity` at its Transform's pose, held, in the
        // world: a root. Once added it moves into a ship whose volume it is
        // in.
        void add(entt::registry& registry, entt::entity entity, JPH::ShapeRefC const& shape, f64 bound);
        // False, logged, when the world has no room for another body: the
        // entity then has no RigidBody.
        bool add_body(entt::registry& registry, entt::entity entity, JPH::BodyCreationSettings const& settings,
                      f64 bound);

        // Awake bodies in every space, the character's inner body left out:
        // it is kinematic, moved every step, and Jolt keeps it active.
        u32 awake_bodies() const;

        void step(entt::registry& registry, Flight const& decide);

        // -- cube.cpp --

        bool cube() const { return cube_owner != entt::null; }

        // Whether a velocity in the world is that of standing still, in the
        // cube if there is one.
        bool still(f64vec3 const& velocity) const { return velocity - world().velocity == f64vec3{0.0}; }

        // Of a body in the world's space, in Jolt or outside the cube.
        Motion motion(RigidBody const& rigid) const;

        // What pulls on a body at a world point, as Jolt is to have it: all of
        // gravity, or in the cube only what is not the same as on its owner,
        // which falls with it. `on_owner` is the gravity there.
        f64vec3 pull(entt::registry const& registry, f64vec3 const& point, f64vec3 const& on_owner) const;

        // No drag, and no sleep, which would stop a drift under 3 cm/s dead.
        static void in_vacuum(JPH::BodyCreationSettings& settings);

        // The world's space becomes the cube of a ship that has just got its
        // body, moving at `velocity`. What is in it already keeps its place and
        // velocity in the world.
        void begin_cube(entt::registry& registry, entt::entity owner, f64vec3 const& velocity);

        // A body of the world's space is placed from another Primary from now on,
        // where it is and as it moves. A ship's space goes along, and a
        // character in that.
        void carry(entt::registry& registry, entt::entity entity, RigidBody& rigid, entt::entity to);

        // After the bodies' poses are read: the cube, and all that is in it, goes
        // over to the sphere of influence that its middle is in now.
        void cross_spheres(entt::registry& registry);

        // Before Jolt's step: what gravity will give each ship in it.
        void note_falls(entt::registry const& registry, f64 dt);

        // After it: the cube moves on along its owner's rail, and what the step
        // did to the owner becomes the rail's, so she is at rest in the middle
        // again.
        void advance_cube(entt::registry& registry, f64 dt);

        // Moves the cube's middle by `by`, and changes its velocity by
        // `faster`, with everything in Jolt left where it is in the world.
        void shift_cube(entt::registry& registry, f64vec3 const& by, JPH::Vec3 faster);

        // After the bodies' poses are read: those outside go on along their
        // rails, and then what has crossed a face leaves Jolt or comes back.
        void follow_rails(entt::registry& registry, f64 dt);

        // -- ship_spaces.cpp --

        // The space of a ship, or the world's for null. Null for a ship
        // that has none.
        Space* find(entt::entity ship);
        Space& space_of(entt::entity ship);

        // The space whose volume a sphere at a point of the world's space reaches
        // into, or that space.
        Space const& containing(f64vec3 const& point, f64 radius) const;
        Space&       containing(f64vec3 const& point, f64 radius);

        // Where a sphere at a world point, now in `current`, belongs. It
        // enters a ship as soon as it reaches into the volume, so a body
        // pressed against a closed door reaches the door's volume, which
        // stands out past the leaves, before the hull stops it; and it
        // leaves only once it is clear of the volume by the margin.
        Space& destination(f64vec3 const& point, f64 radius, Space& current);

        // A space for every ship not yet given one, and, with `elapsed`, the
        // simulated time since the last call, every ship's pose, motion and
        // gravity. The pose is its entity's WorldTransform, so this reads
        // where the last Scene::update put it; or its Transform, if it hangs
        // from a Primary.
        void sync(entt::registry const& registry, optional<f64> elapsed);

        // Every ShipShape not yet taken in, into its ship: a Volume piece as
        // planes in the ship's frame, a Hull piece as a convex shape placed
        // in it. Then a body for every ship with hull pieces and none yet.
        // Poses are in the ship's frame (pose_in_ship), so they hold
        // wherever the ship is.
        void take_shapes(entt::registry& registry);

        // The ship's body in the world: its hull pieces as one compound, of
        // the ship's mass, at its Transform's pose, held like any new body. One
        // far outside the cube there is goes straight onto its rail.
        // The ship's root is then a RigidBody, written by the world.
        void make_ship_body(entt::registry& registry, Space& space);

        // Before each step, a ship with a body takes its frame from it: its
        // pose, velocity and spin, and its acceleration from the change in
        // velocity since the last step, which the gravity aboard subtracts.
        void follow_ships(entt::registry const& registry, f64 dt);

        // Every flown ship's engines for this step, as `decide` says: thrust
        // as a force through its centre of mass, and its spin set outright,
        // which it has already kept to what the RCS can turn.
        void fly_ships(entt::registry& registry, Flight const& decide, f64 dt);

        // Once the step has moved everything: how fast it left each ship that
        // fly_ships flew, to go with the pose it left her in.
        void note_velocities(entt::registry& registry) const;

        // Everything that has crossed a ship's volume moves to the space it
        // is now in. Before each step, so every body steps in its own.
        void transfer(entt::registry& registry);

        // Moves a body into another space: made there with its pose and its
        // velocity in the world, then removed here. Its Transform is
        // reparented to the new space's ship, and its last two poses are
        // carried into its frame, so it draws where it was.
        void move_body(entt::registry const& registry, RigidBody& rigid, Transform& transform, Space& from,
                       Space& to) const;

        // -- character.cpp --

        // The character's feet, in the world.
        f64vec3 feet() const;

        // A new character in `space`, feet and up in its frame; the one
        // there was goes, and its inner body with it.
        void make_character(Space& space, f64vec3 const& feet_local, f64vec3 const& up_local);

        // One step of the character, before the bodies': Jolt's
        // CharacterVirtual sample, generalised to an up that turns with the
        // ground's body. On walkable ground it takes the ground's velocity
        // plus its own, easing toward what is asked, and a jump; in the air
        // it keeps its fall and most of what it had across. All of it in its
        // space's frame.
        void step_character(entt::registry const& registry, f32 dt);

        // Moves the character into another space, keeping where it stands,
        // how it moves in the world and which way is up.
        void move_character(Space& to);
    };
}
