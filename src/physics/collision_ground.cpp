#include "core/pch.hpp"

#include "physics/collision_ground.hpp"

#include "config/physics.hpp"
#include "core/log.hpp"
#include "platform/worker_pool.hpp"
#include "terrain/planet.hpp"
#include "terrain/surface_nets.hpp"
#include "terrain/terrain_field.hpp"
#include "world/transform.hpp"

#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

namespace encke::physics
{
    vector<Ground> grounds(entt::registry const& registry)
    {
        vector<Ground> out;
        for (auto const [entity, planet, world] :
             registry.view<terrain::PlanetTerrain const, WorldTransform const>().each())
        {
            if (planet.terrain)
            {
                out.push_back(Ground{planet.terrain, world.position, world.rotation});
            }
        }
        return out;
    }

    Ground const* nearest_ground(span<Ground const> all, f64vec3 const& point)
    {
        Ground const* best     = nullptr;
        f64           distance = std::numeric_limits<f64>::infinity();
        for (Ground const& ground : all)
        {
            f64 const d = std::abs(glm::length(point - ground.position) - ground.terrain->radius);
            if (d < distance)
            {
                distance = d;
                best     = &ground;
            }
        }
        return best;
    }

    CollisionGround::CollisionGround() = default;

    CollisionGround::~CollisionGround() = default;

    size_t CollisionGround::ChunkIdHash::operator()(ChunkId const& id) const
    {
        size_t hash = std::hash<void const*>{}(id.terrain);
        for (i64 const value : {id.origin.x, id.origin.y, id.origin.z})
        {
            hash = hash * 1'000'003u ^ std::hash<i64>{}(value);
        }
        return hash;
    }

    bool CollisionGround::before(ChunkId const& a, ChunkId const& b) const
    {
        u32 const first  = terrain_order_.at(a.terrain);
        u32 const second = terrain_order_.at(b.terrain);
        return std::tie(first, a.origin.x, a.origin.y, a.origin.z) <
               std::tie(second, b.origin.x, b.origin.y, b.origin.z);
    }

    terrain::TerrainSampler& CollisionGround::sampler(u32 worker, terrain::BodyTerrain const& terrain)
    {
        std::unique_ptr<terrain::TerrainSampler>& slot = samplers_[worker][&terrain];
        if (!slot)
        {
            slot = std::make_unique<terrain::TerrainSampler>(terrain);
        }
        return *slot;
    }

    template<class Visit>
    void CollisionGround::each_chunk(Ground const& ground, f64vec3 const& point, f64 reach, Visit&& visit) const
    {
        terrain::BodyTerrain const& terrain = *ground.terrain;
        i64 const span = static_cast<i64>(terrain::ChunkRequest{}.cells) << lod_;
        f64 const edge = terrain.base_voxel_size * static_cast<f64>(span);

        f64vec3 const local = glm::inverse(ground.rotation) * (point - ground.position);
        i64vec3 const low{glm::floor((local - reach) / edge)};
        i64vec3 const high{glm::floor((local + reach) / edge)};

        for (i64 z = low.z; z <= high.z; ++z)
        {
            for (i64 y = low.y; y <= high.y; ++y)
            {
                for (i64 x = low.x; x <= high.x; ++x)
                {
                    visit(ChunkId{&terrain, i64vec3{x, y, z} * span});
                }
            }
        }
    }

    bool CollisionGround::ensure(Ground const& ground, f64vec3 const& point, f64 reach, u64 step, WorkerPool& pool)
    {
        terrain_order_.try_emplace(ground.terrain.get(), static_cast<u32>(terrain_order_.size()));

        bool ready = true;
        each_chunk(ground, point, reach, [&](ChunkId const& id) {
            auto const found = chunks_.find(id);
            if (found == chunks_.end())
            {
                Chunk chunk;
                chunk.needed = step;
                chunks_.emplace(id, std::move(chunk));
                build(ground, id, pool);
                ready = false;
            }
            else if (!found->second.ready)
            {
                ready = false;
            }
        });
        return ready;
    }

    void CollisionGround::keep(Ground const& ground, f64vec3 const& point, f64 reach, u64 step)
    {
        each_chunk(ground, point, reach, [&](ChunkId const& id) {
            if (auto const found = chunks_.find(id); found != chunks_.end())
            {
                found->second.needed = step;
            }
        });
    }

    void CollisionGround::evict(JPH::BodyInterface& bodies, u64 step)
    {
        // Only built ones: a chunk still building is needed by definition.
        // In grid order, since removing a body is a call Jolt's determinism
        // counts like adding one.
        vector<ChunkId> stale;
        for (auto const& [id, chunk] : chunks_)
        {
            if (chunk.ready && step - chunk.needed > config::physics().collision_keep_steps)
            {
                stale.push_back(id);
            }
        }
        if (stale.empty())
        {
            return;
        }
        std::ranges::sort(stale, [this](ChunkId const& a, ChunkId const& b) { return before(a, b); });

        for (ChunkId const& id : stale)
        {
            Chunk const& chunk = chunks_.at(id);
            if (!chunk.body.IsInvalid())
            {
                bodies.RemoveBody(chunk.body);
                bodies.DestroyBody(chunk.body);
            }
            chunks_.erase(id);
        }
    }

    void CollisionGround::build(Ground const& ground, ChunkId const& id, WorkerPool& pool)
    {
        if (samplers_.size() < pool.size())
        {
            samplers_.resize(pool.size());
        }
        ++building_;

        std::shared_ptr<terrain::BodyTerrain const> const terrain = ground.terrain;
        f64vec3 const corner = ground.position + ground.rotation * (f64vec3{id.origin} * terrain->base_voxel_size);
        f64quat const rotation = ground.rotation;

        pool.submit([this, id, terrain, corner, rotation, level = lod_](u32 worker) -> WorkerPool::Completion {
            terrain::TerrainSampler&    sampler = this->sampler(worker, *terrain);
            terrain::ChunkRequest const request = sampler.chunk(id.origin, level);

            vector<f32> samples(request.sample_count());
            sampler.sample_chunk(request, samples);

            terrain::SurfaceMesh mesh;
            terrain::surface_nets(samples, request.cells, terrain->voxel_size(level), mesh);

            JPH::ShapeRefC shape;
            if (!mesh.indices.empty())
            {
                JPH::VertexList vertices;
                vertices.reserve(mesh.positions.size());
                for (f32vec3 const& p : mesh.positions)
                {
                    vertices.push_back(JPH::Float3{p.x, p.y, p.z});
                }

                JPH::IndexedTriangleList triangles;
                triangles.reserve(mesh.indices.size() / 3);
                for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
                {
                    triangles.push_back(JPH::IndexedTriangle{mesh.indices[i], mesh.indices[i + 1],
                                                             mesh.indices[i + 2], 0});
                }

                // Degenerate triangles, which Surface Nets makes, are
                // dropped by the settings' Sanitize.
                JPH::MeshShapeSettings const   settings{std::move(vertices), std::move(triangles)};
                JPH::ShapeSettings::ShapeResult const result = settings.Create();
                if (result.IsValid())
                {
                    shape = result.Get();
                }
                else
                {
                    log::error("physics: collision chunk failed: %s", result.GetError().c_str());
                }
            }

            return [this, id, shape, corner, rotation] { finish(id, shape, corner, rotation); };
        });
    }

    void CollisionGround::finish(ChunkId const& id, JPH::ShapeRefC const& shape, f64vec3 const& corner,
                                 f64quat const& rotation)
    {
        --building_;
        Chunk& chunk   = chunks_[id];
        chunk.shape    = shape;
        chunk.corner   = corner;
        chunk.rotation = rotation;
        if (shape == nullptr)
        {
            chunk.ready = true;
        }
    }

    // Jolt is deterministic only given the same calls in the same order,
    // body creation included, and chunks come back from the pool in
    // whatever order they finish. So none becomes a body until every
    // chunk asked for is back, and then all of them in grid order. Bodies
    // wait for ground (the world does not step), so what has been asked
    // for by then is the same on every run.
    void CollisionGround::add_built(JPH::BodyInterface& bodies)
    {
        if (building_ > 0)
        {
            return;
        }

        vector<ChunkId> built;
        for (auto const& [id, chunk] : chunks_)
        {
            if (!chunk.ready && chunk.shape != nullptr)
            {
                built.push_back(id);
            }
        }
        std::ranges::sort(built, [this](ChunkId const& a, ChunkId const& b) { return before(a, b); });

        for (ChunkId const& id : built)
        {
            Chunk&                          chunk = chunks_[id];
            JPH::BodyCreationSettings const settings{chunk.shape, to_jolt(chunk.corner), to_jolt(chunk.rotation),
                                                     JPH::EMotionType::Static, kStatic};
            chunk.body  = bodies.CreateAndAddBody(settings, JPH::EActivation::DontActivate);
            chunk.ready = true;
            chunk.shape = nullptr;
        }
    }
}
