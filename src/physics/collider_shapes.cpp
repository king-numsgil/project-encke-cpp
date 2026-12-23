#include "core/pch.hpp"

#include "physics/collider_shapes.hpp"

#include "core/log.hpp"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>

#include <algorithm>

namespace encke::physics
{
    JPH::ShapeRefC box_shape(f32vec3 const& half)
    {
        f32 const radius = std::min(JPH::cDefaultConvexRadius, 0.5f * std::min({half.x, half.y, half.z}));
        return new JPH::BoxShape{JPH::Vec3{half.x, half.y, half.z}, radius};
    }

    JPH::ShapeRefC hull_piece_shape(ShipShape const& piece, f64vec3 const& scale)
    {
        JPH::ShapeSettings::ShapeResult result;
        if (piece.shape.kind == NodeShape::Kind::Box)
        {
            f64vec3 const half = piece.shape.half_extents * scale;
            f32 const radius = std::min(JPH::cDefaultConvexRadius,
                                        0.5f * static_cast<f32>(std::min({half.x, half.y, half.z})));
            result = JPH::BoxShapeSettings{to_jolt_vector(half), radius}.Create();
        }
        else if (piece.mesh != nullptr)
        {
            JPH::Array<JPH::Vec3> points;
            points.reserve(piece.mesh->positions.size());
            for (f32vec3 const& p : piece.mesh->positions)
            {
                points.push_back(to_jolt_vector(f64vec3{p} * scale));
            }
            result = JPH::ConvexHullShapeSettings{points}.Create();
        }
        if (!result.IsValid())
        {
            log::warn("physics: a piece of a ship's hull was not made: %s",
                      result.HasError() ? result.GetError().c_str() : "no vertices");
            return nullptr;
        }
        return result.Get();
    }

    JPH::ShapeRefC ColliderShapes::shape(StaticCollider const& collider, f32vec3 const& scale)
    {
        f32vec3 const half = scale * 0.5f;
        switch (collider.shape)
        {
        case StaticCollider::Shape::Sphere:
            return new JPH::SphereShape{half.x};
        case StaticCollider::Shape::Box:
            return box_shape(half);
        case StaticCollider::Shape::Mesh:
        case StaticCollider::Shape::Hull:
            break;
        }
        if (collider.mesh == nullptr)
        {
            return nullptr;
        }

        auto const key = std::make_tuple(collider.mesh, collider.shape, scale.x, scale.y, scale.z);
        if (auto const found = made_.find(key); found != made_.end())
        {
            return found->second;
        }

        CollisionMesh const&             mesh = *collider.mesh;
        JPH::ShapeSettings::ShapeResult result;
        if (collider.shape == StaticCollider::Shape::Mesh)
        {
            JPH::VertexList vertices;
            vertices.reserve(mesh.positions.size());
            for (f32vec3 const& p : mesh.positions)
            {
                vertices.push_back(JPH::Float3{p.x * scale.x, p.y * scale.y, p.z * scale.z});
            }
            JPH::IndexedTriangleList triangles;
            triangles.reserve(mesh.indices.size() / 3);
            for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
            {
                triangles.push_back(JPH::IndexedTriangle{mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2], 0});
            }
            JPH::MeshShapeSettings const settings{std::move(vertices), std::move(triangles)};
            result = settings.Create();
        }
        else
        {
            JPH::Array<JPH::Vec3> points;
            points.reserve(mesh.positions.size());
            for (f32vec3 const& p : mesh.positions)
            {
                points.push_back(JPH::Vec3{p.x * scale.x, p.y * scale.y, p.z * scale.z});
            }
            JPH::ConvexHullShapeSettings const settings{points};
            result = settings.Create();
        }

        JPH::ShapeRefC shape;
        if (result.IsValid())
        {
            shape = result.Get();
        }
        else
        {
            log::warn("physics: a static %s of %zu triangles was not made: %s",
                      collider.shape == StaticCollider::Shape::Mesh ? "mesh" : "hull", mesh.indices.size() / 3,
                      result.GetError().c_str());
        }
        made_.emplace(key, shape);
        return shape;
    }
}
