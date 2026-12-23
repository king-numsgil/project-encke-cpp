#include "core/pch.hpp"

#include "terrain/chunk_grid.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace encke::terrain
{
    namespace
    {
        MacroChannelSpec const& channel(BodyTerrain const& terrain, MacroChannel which)
        {
            return terrain.macro.channels[static_cast<size_t>(which)];
        }

        f64 channel_bound(BodyTerrain const& terrain, MacroChannel which)
        {
            MacroChannelSpec const& spec = channel(terrain, which);
            return std::abs(static_cast<f64>(spec.bias)) + std::abs(static_cast<f64>(spec.scale));
        }
    }

    size_t NodeKeyHash::operator()(NodeKey const& key) const
    {
        // FNV-1a over the four fields.
        u64 hash = 0xcbf29ce484222325ull;
        for (u64 const part : {static_cast<u64>(key.lod), static_cast<u64>(key.origin.x),
                               static_cast<u64>(key.origin.y), static_cast<u64>(key.origin.z)})
        {
            hash = (hash ^ part) * 0x100000001b3ull;
        }
        return static_cast<size_t>(hash);
    }

    f64 extent_metres(BodyTerrain const& terrain, u32 lod)
    {
        return static_cast<f64>(extent_of(lod)) * terrain.base_voxel_size;
    }

    f64 distance_to(BodyTerrain const& terrain, NodeKey const& key, f64vec3 const& point)
    {
        f64vec3 const low  = f64vec3{key.origin} * terrain.base_voxel_size;
        f64vec3 const high = low + f64vec3{extent_metres(terrain, key.lod)};
        f64vec3 const out  = glm::max(glm::max(low - point, point - high), f64vec3{0.0});
        return glm::length(out);
    }

    NodeKey parent_of(NodeKey const& key)
    {
        i64 const parent_extent = extent_of(key.lod + 1);
        return NodeKey{
            .lod    = key.lod + 1,
            .origin = i64vec3{floor_div(key.origin.x, parent_extent), floor_div(key.origin.y, parent_extent),
                              floor_div(key.origin.z, parent_extent)} *
                      parent_extent,
        };
    }

    f64 height_bound(BodyTerrain const& terrain)
    {
        return channel_bound(terrain, MacroChannel::Height) + detail_bound_from(terrain, 0);
    }

    f64 detail_bound_from(BodyTerrain const& terrain, u32 first)
    {
        f64 const amplitude   = channel_bound(terrain, MacroChannel::DetailAmplitude);
        f64 const persistence = std::min(channel_bound(terrain, MacroChannel::Persistence), 1.0);

        f64 weight = 1.0;
        f64 sum    = 0.0;
        for (u32 octave = 0; octave < terrain.detail.octave_count; ++octave)
        {
            if (octave >= first)
            {
                sum += weight;
            }
            weight *= persistence;
        }
        return amplitude * sum;
    }

    bool chunk_may_have_surface(TerrainSampler& sampler, i64vec3 const& origin, u32 lod, f64 cull_factor)
    {
        BodyTerrain const& terrain = sampler.terrain();

        i64 const     extent  = extent_of(lod);
        f64vec3 const centre  = f64vec3{origin + i64vec3{extent / 2}} * terrain.base_voxel_size;
        f64 const     voxel   = terrain.voxel_size(lod);
        u32 const     octaves = octaves_for_voxel(sampler.octaves(), voxel);
        f64 const     value   = static_cast<f64>(sampler.sample_value(centre, voxel, octaves));

        f64 const half_diag = 0.5 * std::sqrt(3.0) * extent_metres(terrain, lod);
        return std::abs(value) <= cull_factor * half_diag + detail_bound_from(terrain, octaves);
    }

    ChunkPlan plan_chunks(TerrainSampler& sampler, u32 lod, f64 cull_factor)
    {
        BodyTerrain const& terrain = sampler.terrain();

        i64 const extent     = extent_of(lod);
        f64 const bound      = terrain.radius + height_bound(terrain);
        i64 const half_cells = static_cast<i64>(std::ceil(bound / terrain.base_voxel_size));
        i64 const low        = floor_div(-half_cells, extent);
        i64 const high       = floor_div(half_cells, extent);

        ChunkPlan plan{.lod = lod, .kept = {}, .culled = {}, .culled_frontier = {}};
        std::set<array<i64, 3>> kept;
        for (i64 z = low; z <= high; ++z)
        {
            for (i64 y = low; y <= high; ++y)
            {
                for (i64 x = low; x <= high; ++x)
                {
                    i64vec3 const origin = i64vec3{x, y, z} * extent;
                    if (chunk_may_have_surface(sampler, origin, lod, cull_factor))
                    {
                        plan.kept.push_back(origin);
                        kept.insert(array<i64, 3>{{x, y, z}});
                    }
                    else
                    {
                        plan.culled.push_back(origin);
                    }
                }
            }
        }

        for (i64vec3 const& origin : plan.culled)
        {
            i64vec3 const index = origin / extent;
            bool          near  = false;
            for (i64 dz = -1; dz <= 1 && !near; ++dz)
            {
                for (i64 dy = -1; dy <= 1 && !near; ++dy)
                {
                    for (i64 dx = -1; dx <= 1 && !near; ++dx)
                    {
                        near = kept.contains(array<i64, 3>{{index.x + dx, index.y + dy, index.z + dz}});
                    }
                }
            }
            if (near)
            {
                plan.culled_frontier.push_back(origin);
            }
        }
        return plan;
    }

    bool chunk_has_surface(span<f32 const> samples, u32 cells)
    {
        i32 const n    = static_cast<i32>(cells);
        i32 const axis = n + 4;
        auto const inside = [&](i32 x, i32 y, i32 z) {
            return samples[static_cast<size_t>(((z + 2) * axis + (y + 2)) * axis + (x + 2))] < 0.0f;
        };

        // The edges surface_nets owns: from corners 0 to cells - 1, along
        // +x, +y and +z.
        for (i32 z = 0; z < n; ++z)
        {
            for (i32 y = 0; y < n; ++y)
            {
                for (i32 x = 0; x < n; ++x)
                {
                    bool const here = inside(x, y, z);
                    if (here != inside(x + 1, y, z) || here != inside(x, y + 1, z) || here != inside(x, y, z + 1))
                    {
                        return true;
                    }
                }
            }
        }
        return false;
    }
}
