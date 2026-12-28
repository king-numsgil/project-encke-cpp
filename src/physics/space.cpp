#include "core/pch.hpp"

#include "physics/space.hpp"

#include "assets/model.hpp"
#include "world/transform.hpp"

#include <limits>

namespace encke::physics
{
    Pose pose_in_ship(entt::registry const& registry, entt::entity entity, entt::entity ship)
    {
        Pose         pose;
        entt::entity at = entity;
        while (at != ship)
        {
            Transform const* const local = registry.try_get<Transform>(at);
            if (local == nullptr || local->parent == entt::null)
            {
                WorldTransform const& world  = registry.get<WorldTransform>(entity);
                WorldTransform const& frame  = registry.get<WorldTransform>(ship);
                f64quat const         undo   = glm::conjugate(frame.rotation);
                return Pose{.position = undo * (world.position - frame.position),
                            .rotation = undo * world.rotation};
            }
            pose.position = local->position + local->rotation * pose.position;
            pose.rotation = local->rotation * pose.rotation;
            at            = local->parent;
        }
        return pose;
    }

    f64 Space::distance(f64vec3 const& local) const
    {
        f64 nearest = std::numeric_limits<f64>::infinity();
        for (Volume const& piece : volumes)
        {
            // No planes bound nothing: not a piece every point is inside.
            if (piece.planes.empty())
            {
                continue;
            }
            f64 outside = -std::numeric_limits<f64>::infinity();
            for (f64vec4 const& plane : piece.planes)
            {
                outside = std::max(outside, glm::dot(f64vec3{plane}, local) - plane.w);
            }
            nearest = std::min(nearest, outside);
        }
        return nearest;
    }

    Volume volume_from(NodeShape const& shape, CollisionMesh const* mesh, f64vec3 const& position,
                       f64quat const& rotation, f64vec3 const& scale)
    {
        Volume out;
        if (shape.kind == NodeShape::Kind::Box)
        {
            for (glm::length_t axis = 0; axis < 3; ++axis)
            {
                f64vec3 direction{0.0};
                direction[axis]    = 1.0;
                f64vec3 const n    = rotation * direction;
                f64 const     half = shape.half_extents[axis] * scale[axis];
                out.planes.emplace_back(n, glm::dot(n, position) + half);
                out.planes.emplace_back(-n, glm::dot(-n, position) + half);
            }
            return out;
        }
        if (mesh == nullptr || mesh->positions.empty())
        {
            return out;
        }

        vector<f64vec3> points;
        points.reserve(mesh->positions.size());
        f64vec3 centroid{0.0};
        for (f32vec3 const& p : mesh->positions)
        {
            points.push_back(position + rotation * (f64vec3{p} * scale));
            centroid += points.back();
        }
        centroid /= static_cast<f64>(points.size());

        for (size_t i = 0; i + 2 < mesh->indices.size(); i += 3)
        {
            f64vec3 const a = points[mesh->indices[i]];
            f64vec3 n = glm::cross(points[mesh->indices[i + 1]] - a, points[mesh->indices[i + 2]] - a);
            f64 const length = glm::length(n);
            if (length < 1.0e-12)
            {
                continue;
            }
            n /= length;
            if (glm::dot(n, a - centroid) < 0.0)
            {
                n = -n;
            }
            out.planes.emplace_back(n, glm::dot(n, a));
        }
        return out;
    }
}
