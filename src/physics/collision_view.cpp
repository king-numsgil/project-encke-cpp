#include "core/pch.hpp"

#include "physics/world_impl.hpp"
#include "world/transform.hpp"

#include <Jolt/Physics/Collision/CollisionCollector.h>
#include <Jolt/Physics/Collision/TransformedShape.h>

// Every collision shape as triangles, for the debug view.
namespace encke::physics
{
    namespace
    {
        // A body's shape taken apart into the leaf shapes that make it up.
        struct LeafShapes final : JPH::TransformedShapeCollector
        {
            vector<JPH::TransformedShape> shapes;

            void AddHit(JPH::TransformedShape const& shape) override { shapes.push_back(shape); }
        };
    }

    void PhysicsWorld::collision_triangles(
        entt::registry const& registry, function<void(ShapeKind kind, span<f64vec3 const> triangles)> const& visit) const
    {
        if (!impl_)
        {
            return;
        }

        vector<f64vec3> points;
        for (std::unique_ptr<Space> const& space : impl_->spaces)
        {
            JPH::BodyIDVector ids;
            space->system->GetBodies(ids);
            f64vec3 const from =
                space->around != entt::null ? registry.get<WorldTransform>(space->around).position : f64vec3{0.0};

            JPH::BodyLockInterfaceNoLock const& locks = space->system->GetBodyLockInterfaceNoLock();
            for (JPH::BodyID const id : ids)
            {
                JPH::BodyLockRead lock{locks, id};
                if (!lock.Succeeded())
                {
                    continue;
                }
                JPH::Body const& body = lock.GetBody();

                ShapeKind const kind = body.IsStatic()           ? (body.GetUserData() == kStaticProp ? ShapeKind::Static
                                                                                                      : ShapeKind::Ground)
                                       : !body.IsInBroadPhase() ? ShapeKind::Held
                                       : body.IsActive()        ? ShapeKind::Awake
                                                                : ShapeKind::Asleep;

                // Triangulated relative to the centre of mass, in f32, then
                // placed in f64: a chunk's corner is millions of metres out,
                // and a ship's frame is carried into the world. Only leaf
                // shapes triangulate, so a compound, such as the character's
                // offset inner capsule, is taken apart first.
                JPH::RVec3 const centre = body.GetCenterOfMassPosition();
                points.clear();

                LeafShapes leaves;
                body.GetTransformedShape().CollectTransformedShapes(JPH::AABox::sBiggest(), leaves);
                for (JPH::TransformedShape const& leaf : leaves.shapes)
                {
                    JPH::Shape::GetTrianglesContext context;
                    leaf.GetTrianglesStart(context, JPH::AABox::sBiggest(), centre);
                    constexpr int                  kBatch = 256;
                    array<JPH::Float3, 3 * kBatch> batch{};
                    for (;;)
                    {
                        int const count = leaf.GetTrianglesNext(context, kBatch, batch.data());
                        if (count <= 0)
                        {
                            break;
                        }
                        for (size_t index = 0; index < static_cast<size_t>(3 * count); ++index)
                        {
                            f64vec3 const local = from_jolt(centre) + f64vec3{batch[index].x, batch[index].y,
                                                                              batch[index].z};
                            points.push_back(from + space->to_world(local));
                        }
                    }
                }
                visit(kind, points);
            }
        }
    }
}
