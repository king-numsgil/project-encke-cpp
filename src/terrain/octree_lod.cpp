#include "core/pch.hpp"

#include "terrain/octree_lod.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace encke::terrain
{
    u32 root_lod(BodyTerrain const& terrain)
    {
        f64 const bound = terrain.radius + height_bound(terrain);
        u32       lod   = 0;
        while (extent_metres(terrain, lod) < bound)
        {
            ++lod;
        }
        return lod;
    }

    f64 impostor_distance(BodyTerrain const& terrain, OctreeSettings const& settings)
    {
        return (settings.split_factor + std::sqrt(3.0)) * extent_metres(terrain, root_lod(terrain));
    }

    f64 map_priority(BodyTerrain const& terrain, OctreeSettings const& settings)
    {
        return settings.split_factor * extent_metres(terrain, settings.map_lod);
    }

    Geomorph geomorph_for(BodyTerrain const& terrain, u32 lod, OctreeSettings const& settings)
    {
        f64 const extent = extent_metres(terrain, lod);
        f64 const voxel  = terrain.voxel_size(lod);
        f64 const k      = settings.split_factor;

        f64 start = lod <= settings.finest_lod ? k * extent : (k + 1.0) * extent;
        f64 end   = 2.0 * k * extent - 2.0 * voxel;
        if (lod >= root_lod(terrain))
        {
            start = std::numeric_limits<f32>::max();
            end   = start;
        }

        return Geomorph{
            .start   = static_cast<f32>(start),
            .end     = static_cast<f32>(end),
            .extent  = static_cast<f32>(extent),
            .voxel   = static_cast<f32>(voxel),
            .coarser = 0,
            .finer   = 0,
        };
    }

    f64 surface_clearance(TerrainSampler& sampler, f64vec3 const& camera, OctreeSettings const& settings)
    {
        f64 const voxel   = sampler.terrain().voxel_size(settings.finest_lod);
        u32 const octaves = octaves_for_voxel(sampler.octaves(), voxel);
        f64 const value   = static_cast<f64>(sampler.sample_value(camera, voxel, octaves));
        return std::max(value, 0.0) / settings.cull_factor;
    }

    vector<NodeKey> select_leaves(BodyTerrain const& terrain, f64vec3 const& camera, OctreeSettings const& settings,
                                  function<bool(NodeKey const&)> const& may_have_surface, f64 clearance)
    {
        vector<NodeKey> leaves;

        function<void(NodeKey const&)> descend = [&](NodeKey const& key) {
            if (!may_have_surface(key))
            {
                return;
            }
            f64 const extent   = extent_metres(terrain, key.lod);
            f64 const distance = std::max(distance_to(terrain, key, camera), clearance);
            if (key.lod > settings.finest_lod && distance < settings.split_factor * extent)
            {
                i64 const half = extent_of(key.lod - 1);
                for (i64 z = 0; z < 2; ++z)
                {
                    for (i64 y = 0; y < 2; ++y)
                    {
                        for (i64 x = 0; x < 2; ++x)
                        {
                            descend(NodeKey{.lod = key.lod - 1, .origin = key.origin + i64vec3{x, y, z} * half});
                        }
                    }
                }
                return;
            }
            leaves.push_back(key);
        };

        // Eight roots about the centre.
        u32 const root   = root_lod(terrain);
        i64 const extent = extent_of(root);
        for (i64 z = -1; z < 1; ++z)
        {
            for (i64 y = -1; y < 1; ++y)
            {
                for (i64 x = -1; x < 1; ++x)
                {
                    descend(NodeKey{.lod = root, .origin = i64vec3{x, y, z} * extent});
                }
            }
        }
        return leaves;
    }
}
