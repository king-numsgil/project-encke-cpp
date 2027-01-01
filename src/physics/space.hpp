#pragma once

#include "physics/jolt.hpp"

#include <algorithm>
#include <memory>

namespace encke
{
    struct CollisionMesh;
    struct NodeShape;
}

namespace encke::physics
{
    // A view's entities by their index, oldest first. A storage
    // iterates newest first, so pieces taken in two batches as a model
    // loads would come in another order than the same pieces taken at
    // once, and Jolt's results depend on the order bodies are made in.
    template<class View>
    vector<entt::entity> in_entity_order(View const& view)
    {
        vector<entt::entity> entities(view.begin(), view.end());
        std::ranges::sort(entities, {}, [](entt::entity e) { return entt::to_entity(e); });
        return entities;
    }

    struct Pose
    {
        f64vec3 position{0.0};
        f64quat rotation{1.0, 0.0, 0.0, 0.0};
    };

    // An entity's pose in its ship's frame. Composed down the parent
    // chain when the ship is an ancestor, so it comes out the same to the
    // last bit wherever the ship stands; else its WorldTransform taken
    // into the ship's, which rounds differently as the ship moves.
    Pose pose_in_ship(entt::registry const& registry, entt::entity entity, entt::entity ship);

    // A convex piece of a ship's volume, as the planes bounding it in the
    // ship's frame: xyz an outward unit normal, w its distance from the
    // origin, so a point is inside where every dot(n, p) - w is under 0.
    struct Volume
    {
        vector<f64vec4> planes;
    };

    // A box's six planes, or a convex mesh's, one per triangle, placed by
    // `position` and `rotation` after `scale`. A triangle's normal is
    // turned outward from the mesh's centroid, whichever way it winds.
    Volume volume_from(NodeShape const& shape, CollisionMesh const* mesh, f64vec3 const& position,
                       f64quat const& rotation, f64vec3 const& scale);

    // A piece of a ship's hull, waiting for the ship's body to be made.
    struct HullPiece
    {
        JPH::ShapeRefC shape;
        f64vec3        position{0.0};
        f64quat        rotation{1.0, 0.0, 0.0, 0.0};
    };

    // A physics space: one Jolt system, the world's or a ship's. A ship's
    // frame is its entity's world pose, read once an update. The world's is
    // the identity, or, in space, the cube's: never turned, and moving with its
    // owner. So the conversions hold for all.
    struct Space
    {
        entt::entity                        ship = entt::null;   // null: the world's
        vector<Volume>                      volumes;
        std::unique_ptr<JPH::PhysicsSystem> system;

        // A ship whose Hull shapes have been taken in: its pieces until
        // its body is made, and then whether it has one, whose pose and
        // motion the frame follows step by step.
        vector<HullPiece> hull;
        bool              body = false;

        // The Primary the frame is placed from: what "world" means in everything
        // below is this one's centre, or, with null, the world itself. Two spaces'
        // positions compare only if theirs is the same.
        entt::entity around = entt::null;

        f64vec3 position{0.0};
        f64quat rotation{1.0, 0.0, 0.0, 0.0};

        // The frame's velocity, spin (radians a second about a world
        // axis) and acceleration, from its pose across updates.
        f64vec3 velocity{0.0};
        f64vec3 spin{0.0};
        f64vec3 acceleration{0.0};
        bool    placed = false;

        // Of a ship in space: the velocity that gravity gave it in the last
        // step, world, m/s. What else changed its velocity is felt aboard.
        f64vec3 fallen{0.0};

        // A ship's gravity in its own frame, this update's: the world's
        // at the ship less the ship's acceleration.
        f64vec3 gravity{0.0};

        bool world() const { return ship == entt::null; }

        f64vec3 to_world(f64vec3 const& local) const { return position + rotation * local; }
        f64vec3 to_local(f64vec3 const& point) const { return glm::conjugate(rotation) * (point - position); }
        f64vec3 vector_to_world(f64vec3 const& v) const { return rotation * v; }
        f64vec3 vector_to_local(f64vec3 const& v) const { return glm::conjugate(rotation) * v; }

        // The frame's own velocity at a world point, which a body keeps
        // leaving it and gives up entering it.
        f64vec3 carried(f64vec3 const& point) const { return velocity + glm::cross(spin, point - position); }

        // How far a point in the frame is outside the volume, negative
        // inside: the least over its pieces of the most over each
        // piece's planes, which is exact inside and never more than the
        // true distance outside. Infinite with no volume.
        f64 distance(f64vec3 const& local) const;
    };
}
