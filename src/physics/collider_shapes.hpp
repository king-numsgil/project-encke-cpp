#pragma once

#include "physics/components.hpp"
#include "physics/jolt.hpp"

#include <map>
#include <memory>
#include <tuple>

namespace encke::physics
{
    // A box of these half extents. Jolt's default convex radius rounds its
    // edges by 5 cm; one thinner than that takes a smaller radius.
    JPH::ShapeRefC box_shape(f32vec3 const& half);

    // A piece of a ship's hull at `scale`: a box, or the convex hull of its
    // mesh. Null, logged, if it could not be made.
    JPH::ShapeRefC hull_piece_shape(ShipShape const& piece, f64vec3 const& scale);

    // StaticColliders' shapes. Mesh and hull ones are kept, by their
    // triangles, kind and scale, so a mesh instanced many times is built once.
    class ColliderShapes
    {
    public:
        // A StaticCollider's shape at `scale`, which is baked into a mesh's
        // or hull's points. Null if it could not be made, logged once.
        JPH::ShapeRefC shape(StaticCollider const& collider, f32vec3 const& scale);

    private:
        // Null where the shape failed, so it fails once.
        std::map<std::tuple<std::shared_ptr<CollisionMesh const>, StaticCollider::Shape, f32, f32, f32>,
                 JPH::ShapeRefC>
            made_;
    };
}
