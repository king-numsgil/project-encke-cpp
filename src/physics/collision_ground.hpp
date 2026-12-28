#pragma once

#include "physics/jolt.hpp"

#include <memory>
#include <unordered_map>

namespace encke
{
    class WorkerPool;
}

namespace encke::terrain
{
    struct BodyTerrain;
    class TerrainSampler;
}

namespace encke::physics
{
    // A body with terrain, where it is this frame.
    struct Ground
    {
        std::shared_ptr<terrain::BodyTerrain const> terrain;
        f64vec3                                     position{0.0};
        f64quat                                     rotation{1.0, 0.0, 0.0, 0.0};
    };

    vector<Ground> grounds(entt::registry const& registry);

    // The one nearest `point`, by the terrain's reference sphere; null with
    // none.
    Ground const* nearest_ground(span<Ground const> all, f64vec3 const& point);

    // The terrain as static bodies in the world's space: chunks at one LOD,
    // meshed on the worker pool where something asks for them, and freed once
    // nothing has kept them for collision_keep_steps. `step` below is
    // the count of physics steps taken so far.
    //
    // Its jobs hold its address, so it must not move or go while building()
    // is over zero.
    class CollisionGround
    {
    public:
        CollisionGround();
        ~CollisionGround();

        CollisionGround(CollisionGround const&)            = delete;
        CollisionGround& operator=(CollisionGround const&) = delete;

        // The terrain LOD bodies collide with. Before anything is built.
        void set_lod(u32 lod) { lod_ = lod; }
        u32  lod() const { return lod_; }

        // Every collision chunk within `reach` of `point`, requested if new.
        // Returns whether all of them are built.
        bool ensure(Ground const& ground, f64vec3 const& point, f64 reach, u64 step, WorkerPool& pool);

        // Marks every built or building chunk within `reach` of `point` as
        // needed now.
        void keep(Ground const& ground, f64vec3 const& point, f64 reach, u64 step);

        // Removes chunks no body has kept for collision_keep_steps.
        void evict(JPH::BodyInterface& bodies, u64 step);

        // What the pool has finished becomes bodies, once nothing is building.
        void add_built(JPH::BodyInterface& bodies);

        // Chunks on the pool, and chunks built or building, surface or not.
        u32    building() const { return building_; }
        size_t size() const { return chunks_.size(); }

    private:
        // A collision chunk: a terrain body's chunk at lod_, by its corner on
        // the grid.
        struct ChunkId
        {
            terrain::BodyTerrain const* terrain = nullptr;
            i64vec3                     origin{0};

            bool operator==(ChunkId const&) const = default;
        };

        struct ChunkIdHash
        {
            size_t operator()(ChunkId const& id) const;
        };

        struct Chunk
        {
            bool        ready = false;
            JPH::BodyID body;   // invalid where the chunk has no surface

            // Built and waiting to become a body: see add_built.
            JPH::ShapeRefC shape;
            f64vec3        corner{0.0};
            f64quat        rotation{1.0, 0.0, 0.0, 0.0};

            // The step count when a body was last near enough to keep it.
            u64 needed = 0;
        };

        // The order chunks become bodies in, and stop being them: by terrain,
        // in the order each was first asked for, then by grid corner. Not by
        // the terrain's address, which differs from run to run, and Jolt's
        // results follow the order of these calls.
        bool before(ChunkId const& a, ChunkId const& b) const;

        // Calls `visit` with every collision chunk's id within `reach` of
        // `point`, on the ground's grid.
        template<class Visit>
        void each_chunk(Ground const& ground, f64vec3 const& point, f64 reach, Visit&& visit) const;

        // Meshes a collision chunk on the pool, the way the octree meshes a
        // drawn one without its morph targets or skirts; finish() takes it
        // once it is back.
        void build(Ground const& ground, ChunkId const& id, WorkerPool& pool);
        void finish(ChunkId const& id, JPH::ShapeRefC const& shape, f64vec3 const& corner, f64quat const& rotation);

        terrain::TerrainSampler& sampler(u32 worker, terrain::BodyTerrain const& terrain);

        std::unordered_map<ChunkId, Chunk, ChunkIdHash> chunks_;
        u32                                             building_ = 0;
        u32                                             lod_      = 0;

        // Each terrain's place in before(), given at its first ensure().
        // Bodies ask in registry order, so it is the same on every run.
        std::unordered_map<terrain::BodyTerrain const*, u32> terrain_order_;

        // One per pool worker, each keyed by terrain, made on first use by
        // that worker alone.
        vector<std::unordered_map<terrain::BodyTerrain const*, std::unique_ptr<terrain::TerrainSampler>>> samplers_;
    };
}
