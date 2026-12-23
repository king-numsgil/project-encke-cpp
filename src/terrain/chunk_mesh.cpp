#include "core/pch.hpp"

#include "terrain/chunk_mesh.hpp"

#include "assets/asset_manager.hpp"
#include "terrain/ground.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace encke::terrain
{
    namespace
    {
        // certainly_empty's lattice, in voxels. The field's slope is taken as
        // kProbeSlope, over the steepest planet_test has measured at any
        // scale, 4.6 at LOD 0 across a quarter-metre voxel.
        constexpr i64 kProbeStep  = 4;
        constexpr f64 kProbeSlope = 5.0;
    }

    void to_vertices(SurfaceMesh const& mesh, f64vec3 const& corner, f64 radius, span<f32 const> temperature,
                     span<f32 const> moisture, MeshData& data)
    {
        f64 const tile = kUvPeriod;

        // Per face axis: the directions u and v run along.
        array<f64vec3, 3> const u_axes{{{0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}, {1.0, 0.0, 0.0}}};
        array<f64vec3, 3> const v_axes{{{0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}, {0.0, 1.0, 0.0}}};

        array<f64vec2, 3> offsets{};
        for (size_t face = 0; face < 3; ++face)
        {
            offsets[face] = f64vec2{std::floor(glm::dot(corner, u_axes[face]) / tile),
                                    std::floor(glm::dot(corner, v_axes[face]) / tile)} *
                            tile;
        }

        data.vertices.resize(mesh.positions.size());
        for (size_t i = 0; i < mesh.positions.size(); ++i)
        {
            f64vec3 const point = corner + f64vec3{mesh.positions[i]};
            f64vec3 const size  = glm::abs(point);
            size_t const  face  = size.x >= size.y && size.x >= size.z ? 0 : (size.y >= size.z ? 1 : 2);

            f64vec3 const& u_axis = u_axes[face];
            f64vec3 const& v_axis = v_axes[face];
            f64vec3 const  normal{mesh.normals[i]};

            // +u laid into the surface, and the sign that makes
            // cross(normal, tangent) * w point to -v, the top of the image.
            f64vec3 tangent = u_axis - normal * glm::dot(normal, u_axis);
            if (glm::length(tangent) < 1e-6)
            {
                tangent = v_axis - normal * glm::dot(normal, v_axis);
            }
            tangent     = glm::normalize(tangent);
            f64 const w = glm::dot(glm::cross(normal, tangent), -v_axis) >= 0.0 ? 1.0 : -1.0;

            data.vertices[i] = Vertex{
                .position = mesh.positions[i],
                .normal   = mesh.normals[i],
                .tangent  = f32vec4{f32vec3{tangent}, static_cast<f32>(w)},
                .uv       = f32vec2{static_cast<f32>(glm::dot(point, u_axis) - offsets[face].x),
                                    static_cast<f32>(glm::dot(point, v_axis) - offsets[face].y)},
            };
        }
        data.indices = mesh.indices;

        data.terrain.resize(mesh.positions.size());
        for (size_t i = 0; i < mesh.positions.size(); ++i)
        {
            data.terrain[i] = TerrainVertex{
                .morph_position = mesh.coarse_positions[i],
                .morph_normal   = pack_normal(mesh.coarse_normals[i]),
                .materials      = ground_materials(corner + f64vec3{mesh.positions[i]}, mesh.normals[i], radius,
                                                   temperature[i], moisture[i]),
            };
        }
    }

    void add_skirts(SurfaceMesh& mesh, f32 depth)
    {
        auto const key = [](u32 from, u32 to) { return (u64{from} << 32) | u64{to}; };

        std::unordered_set<u64> edges;
        edges.reserve(mesh.indices.size());
        for (size_t i = 0; i < mesh.indices.size(); i += 3)
        {
            for (size_t corner = 0; corner < 3; ++corner)
            {
                edges.insert(key(mesh.indices[i + corner], mesh.indices[i + (corner + 1) % 3]));
            }
        }

        std::unordered_map<u32, u32> skirt;
        auto const lowered = [&](u32 vertex) {
            auto const [found, added] = skirt.try_emplace(vertex, static_cast<u32>(mesh.positions.size()));
            if (added)
            {
                f32vec3 const normal = mesh.normals[vertex];
                mesh.positions.push_back(mesh.positions[vertex] - normal * depth);
                mesh.normals.push_back(normal);
                mesh.cells.push_back(mesh.cells[vertex]);
                if (!mesh.coarse_positions.empty())
                {
                    mesh.coarse_positions.push_back(mesh.coarse_positions[vertex] - normal * depth);
                    mesh.coarse_normals.push_back(mesh.coarse_normals[vertex]);
                }
            }
            return found->second;
        };

        size_t const triangles = mesh.indices.size();
        for (size_t i = 0; i < triangles; i += 3)
        {
            for (size_t corner = 0; corner < 3; ++corner)
            {
                u32 const from = mesh.indices[i + corner];
                u32 const to   = mesh.indices[i + (corner + 1) % 3];
                if (edges.contains(key(to, from)))
                {
                    continue;
                }
                // Wound as the missing neighbour's triangle would be.
                u32 const from_low = lowered(from);
                u32 const to_low   = lowered(to);
                mesh.indices.insert(mesh.indices.end(), {to, from, from_low, to, from_low, to_low});
            }
        }
    }

    bool certainly_empty(TerrainSampler& sampler, ChunkRequest const& request, vector<f32>& probe)
    {
        i64 const stride = i64{1} << request.lod;

        // Samples run from corner -2 to cells + 1; the lattice from -2
        // past cells + 1, in whole steps.
        u32 const width  = request.samples_per_axis() - 1;
        u32 const points = (width + static_cast<u32>(kProbeStep) - 1) / static_cast<u32>(kProbeStep) + 1;
        probe.resize(static_cast<size_t>(points) * points * points);
        sampler.sample_grid(request.origin - i64vec3{2 * stride}, kProbeStep * stride, u32vec3{points},
                            request.detail_octaves, probe);

        f64 const voxel = sampler.terrain().voxel_size(request.lod);
        auto const reach =
            static_cast<f32>(kProbeSlope * 0.5 * std::sqrt(3.0) * static_cast<f64>(kProbeStep) * voxel);
        bool const outside = probe.front() > 0.0f;
        return std::ranges::all_of(probe, [&](f32 value) { return outside ? value > reach : value < -reach; });
    }
}
