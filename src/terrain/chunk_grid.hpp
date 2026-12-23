#pragma once

#include "terrain/terrain_field.hpp"

namespace encke::terrain
{
    // An octree node: a chunk at one LOD, named by its corner on the grid.
    // Implicit: a node's children are the eight chunks of the next LOD down
    // inside it, found by arithmetic, and nothing stores the tree.
    struct NodeKey
    {
        u32     lod = 0;
        i64vec3 origin{0};

        bool operator==(NodeKey const&) const = default;
    };

    struct NodeKeyHash
    {
        size_t operator()(NodeKey const& key) const;
    };

    // Rounds toward negative infinity; `divisor` is positive.
    constexpr i64 floor_div(i64 value, i64 divisor)
    {
        i64 const quotient = value / divisor;
        return value % divisor < 0 ? quotient - 1 : quotient;
    }

    // A chunk's edge in grid points and in metres.
    constexpr i64 extent_of(u32 lod)
    {
        return i64{32} << lod;
    }

    f64 extent_metres(BodyTerrain const& terrain, u32 lod);

    // How far `point` is from the chunk's box; 0 inside it.
    f64 distance_to(BodyTerrain const& terrain, NodeKey const& key, f64vec3 const& point);

    NodeKey parent_of(NodeKey const& key);

    // A conservative bound on |height| anywhere: the height channel's bias
    // plus its scale, and the detail amplitude's over every octave at a
    // weight of at most one. Graphs are taken to stay within [-1, 1].
    f64 height_bound(BodyTerrain const& terrain);

    // The most the detail octaves from `first` on can move the field: the
    // largest amplitude times the largest weights those octaves can have.
    f64 detail_bound_from(BodyTerrain const& terrain, u32 first);

    // Whether the surface may cross the chunk at `origin`, `lod`, or any chunk
    // inside it at a finer LOD: |SDF| at its centre within cull_factor
    // half-diagonals, plus what the octaves this LOD leaves out could add.
    // The field is not a true distance -- its gradient is 1 plus the
    // terrain's slope -- so cull_factor is the Lipschitz bound the test
    // trusts, and 1 is not safe.
    bool chunk_may_have_surface(TerrainSampler& sampler, i64vec3 const& origin, u32 lod, f64 cull_factor);

    // The chunks of the body's bounding cube at one LOD, split by
    // chunk_may_have_surface.
    struct ChunkPlan
    {
        u32             lod = 0;
        vector<i64vec3> kept;
        vector<i64vec3> culled;
        // Culled chunks sharing a face, edge or corner with a kept one. If the
        // surface crossed any culled chunk it would cross one of these: it is
        // closed and connected and passes through kept chunks.
        vector<i64vec3> culled_frontier;
    };
    ChunkPlan plan_chunks(TerrainSampler& sampler, u32 lod, f64 cull_factor);

    // Whether any edge a chunk owns changes sign: whether surface_nets would
    // emit anything for it. Samples as sample_chunk lays them out.
    bool chunk_has_surface(span<f32 const> samples, u32 cells);
}
