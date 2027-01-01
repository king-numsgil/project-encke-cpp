#pragma once

#include "physics/ship_flight.hpp"

#include <memory>

namespace encke
{
    class WorkerPool;
}

namespace encke::physics
{
    // Every rigid body in the scene, simulated by Jolt at a fixed rate
    // (assets/config/physics.json), in f64 world positions (the library is built double-precision).
    // Gravity is each body's own: toward the centre of the nearest Body with
    // a surface gravity, falling off with the square of the distance.
    //
    // In space, with a CubeOwner, Jolt has only a cube around that ship, and
    // positions relative to it; what is outside follows its rail (cube.cpp).
    // What is called the world here is then the frame of the body the cube goes
    // about, a Primary (world/orbits.hpp), and a body placed in space is a child
    // of one. Only that one pulls, and past the edge of its sphere of influence
    // the next does: the Transforms' parents change, and nothing moves.
    //
    // The ground is the terrain's, as collision meshes of chunks at one LOD,
    // physics.json's collision_lod by default, built on the worker pool around each moving body
    // and kept. A body is held out of the simulation until the chunks around
    // it are built, and while any chunk a moving body needs is still being
    // built the world does not step at all: nothing falls through ground
    // that is on its way, and the simulation does not depend on how long the
    // pool took.
    //
    // A ship (an entity with a ShipSpace) has a space of its own, a second
    // Jolt system fixed to its frame, for what is aboard; see ShipSpace. The
    // world's and every ship's step together, one after another, and a body
    // or the character moves between them as it crosses a ship's volume.
    //
    // Jolt's jobs run on its own thread pool, one thread per logical
    // processor the physical cores leave over (the hyperthreads beside the
    // terrain workers), plus the main thread, which works while it waits for
    // a step.
    //
    // Main thread only; chunk completions run in the pool's drain().
    // What a walking character is asked to do over the next steps.
    struct CharacterInput
    {
        // The velocity wanted along the ground, world space, m/s; only its
        // part across the character's up counts.
        f64vec3 move{0.0};
        // Held: jumps whenever it stands on walkable ground.
        bool jump = false;
    };

    struct CharacterState
    {
        f64vec3 feet{0.0};       // between the last two steps, like a body's pose
        f64vec3 up{0.0, 1.0, 0.0};
        f64vec3 velocity{0.0};
        bool    on_ground = false;
        // Waiting for the ground around it to be built; it does not move.
        bool held = true;
    };

    class PhysicsWorld
    {
    public:
        PhysicsWorld();
        ~PhysicsWorld();

        PhysicsWorld(PhysicsWorld const&)            = delete;
        PhysicsWorld& operator=(PhysicsWorld const&) = delete;

        // Sets up Jolt with `threads` workers of its own; 0 steps on the
        // calling thread alone. Bodies collide with the terrain at
        // `collision_lod`.
        void init(u32 threads, u32 collision_lod);

        // Who decides what the flown ships' engines do, before each step from
        // now on. Without one they coast. Kept by rebuild().
        void set_flight(Flight flight) { flight_ = std::move(flight); }

        // Holds everything in space where its rail has it, for a scenario to wait
        // without a ship going round the Earth meanwhile. Nothing falls and
        // nothing coasts, but velocities stay, thrust changes them, and in the
        // cube things move about one another as ever. Kept by rebuild().
        void hold_orbits(bool hold) { hold_orbits_ = hold; }

        // A dynamic box on `entity`, a root, or in space a child of a Primary:
        // its size is the Transform's scale, its pose the Transform's. Held
        // until the ground around it is built.
        void add_box(entt::registry& registry, entt::entity entity);

        // A dynamic sphere, its diameter the Transform's scale on x.
        void add_sphere(entt::registry& registry, entt::entity entity);

        // Starts over as init() left it: every body, space, ground chunk and
        // the character gone, and the RigidBody, StaticBody and
        // ShipShapeTaken components it put on entities removed, so the next
        // add_static_colliders() takes the scene in again. Waits for ground
        // chunks still building, draining `pool`. Removing bodies one by one
        // would leave Jolt in a state a fresh run never has, and what steps
        // next would differ from one in its last bits; a stack of falling
        // boxes makes that visible. A ship's root keeps the Transform the
        // world last wrote; put it back first for a fresh start.
        void rebuild(entt::registry& registry, WorkerPool& pool);

        // Static bodies for every StaticCollider in the registry that has
        // none yet, at its WorldTransform, in the registry's order, which is
        // the same on every run: in the world's space, its ship's, or both,
        // as it says. Each is marked with a StaticBody. They never move in
        // their space. Called once the scene is built and its transforms
        // composed, and after every Scene::update that leaves no model still to
        // spawn: Jolt's results depend on which bodies were made together, and
        // so all of a ship's are, however her files load. A ship's space is
        // made here the first time it is seen, and its ShipShapes are taken in
        // here as they spawn: its volume grows by each Volume piece, and once
        // Hull pieces have come the ship's root becomes a dynamic body of their
        // compound.
        void add_static_colliders(entt::registry& registry);

        // Builds the ground bodies need and steps. With `fixed_frame`, one
        // step exactly, whatever `seconds` says, so a scenario steps the same
        // however fast frames come; otherwise as many steps as `seconds` of
        // wall clock hold, at most a few, and the Transforms are interpolated
        // between the last two. Before Scene::update, which composes the
        // Transforms it writes.
        void update(entt::registry& registry, WorkerPool& pool, f64 seconds, bool fixed_frame);

        // One walking character, standing with its feet at `feet`: a
        // capsule, sized by "character" in physics.json, moved by Jolt's
        // CharacterVirtual, kinematic, which walks slopes up to
        // max_slope_degrees, climbs steps and keeps to the ground going down,
        // and pushes bodies. Bodies bump into it through a kinematic capsule
        // inside it. Its up is away from the nearest pulling body, as
        // gravity is. Held, like a body, until the ground around it is
        // built. Replaces the one there was.
        void add_character(entt::registry const& registry, f64vec3 const& feet);
        void remove_character();
        bool has_character() const;

        // Moves it there at once, still, as a camera step does.
        void teleport_character(f64vec3 const& feet);

        // What the steps from now on are asked, until set again.
        void set_character_input(CharacterInput const& input);

        optional<CharacterState> character() const;

        // The up a character at `point` stands to: away from the nearest
        // pulling body, or, aboard a ship, against the ship's gravity.
        f64vec3 up_at(entt::registry const& registry, f64vec3 const& point) const;

        // Nothing held, no ground being built, every body asleep, and the
        // character, if there is one, standing still. In space, everything in
        // the cube at rest in it, and the cube itself not going anywhere.
        bool idle() const;

        u32 bodies() const;
        u32 awake() const;

        // Steps taken since init; frames waiting on ground take none.
        u64 steps() const;

        // How long the planets have gone round since init, seconds. It stands
        // still while orbits are held.
        f64 clock() const;

        // Collision chunks built or building, surface or not.
        u32 collision_chunks() const;

        // Ships with a space of their own, and whether the character is in
        // one.
        u32  ship_spaces() const;
        bool character_aboard() const;

        // Every ship of the game's as it is now, between two steps, flown or
        // not and loaded or not, by id: for a save.
        vector<ShipStep> ships(entt::registry const& registry) const;

        // What a collision shape belongs to, for the debug view.
        enum class ShapeKind
        {
            Ground,   // a terrain collision chunk
            Static,   // a StaticCollider: the scene's props
            Held,     // a body waiting for its ground
            Awake,
            Asleep,
        };

        // Every body's collision shape as triangles in the frame of the
        // WorldTransforms, three points each, one call per body. Shapes come from Jolt's own
        // triangulation, so a sphere is a faceted one, and a box shows its
        // faces' diagonals.
        void collision_triangles(entt::registry const&                                                     registry,
                                 function<void(ShapeKind kind, span<f64vec3 const> triangles)> const& visit) const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
        Flight                flight_;
        bool                  hold_orbits_ = false;
    };
}
