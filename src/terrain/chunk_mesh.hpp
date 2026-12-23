#pragma once

#include "terrain/surface_nets.hpp"
#include "terrain/terrain_field.hpp"

namespace encke
{
    struct MeshData;
}

// What the octree's meshing jobs do around surface_nets: rule a chunk out
// before sampling it, close its seams, and make its render vertices.
namespace encke::terrain
{
    // UVs are offset by whole multiples of this, which every ground set's
    // tile must divide; a power of two, so exact in f32 as in f64.
    inline constexpr f64 kUvPeriod = 16.0;

    // Surface nets output as render vertices, UVs in metres for tiling
    // materials. Each vertex is projected onto the face of the body's
    // cube its position points through, from the body's centre: the two
    // other body-relative coordinates are u and v. Triangles whose
    // corners pick different faces, along the cube's edges, are smeared.
    //
    // Those coordinates reach thousands of kilometres, where f32 steps
    // by tens of centimetres, a hundred texels, and the GPU's per-pixel
    // interpolation rounds differently as the view turns: the texture and
    // its normal map swim. So each chunk subtracts, per face, a whole
    // number of kUvPeriod taken from its corner, in f64. Every material
    // repeats within the period, so it is unchanged, and neighbouring
    // chunks' offsets differ by whole periods, so it stays continuous
    // across them; and a chunk's UVs are no bigger than the chunk. Near
    // the camera that is metres.
    //
    // Each vertex's materials come from its climate, `temperature` and
    // `moisture`, one per vertex, and its altitude and slope.
    void to_vertices(SurfaceMesh const& mesh, f64vec3 const& corner, f64 radius, span<f32 const> temperature,
                     span<f32 const> moisture, MeshData& data);

    // How far a skirt hangs below its chunk's edge, in the chunk's voxels.
    inline constexpr f32 kSkirtVoxels = 4.0f;

    // Hangs a skirt from every edge of the mesh that only one of its
    // triangles uses, which are the edges where it meets its
    // neighbours: a strip from the edge to a copy of it `depth` inward
    // along each vertex's normal, into the ground. Next to a coarser
    // neighbour, where fine and coarse disagree on which parent cells
    // the surface crosses, the morph cannot close the seam, and a view
    // through the gap would otherwise reach the sky. The copies keep the
    // same offset from their morph targets, so a skirt morphs with its
    // edge.
    void add_skirts(SurfaceMesh& mesh, f32 depth);

    // Most chunks the cull keeps have no surface: near it, but whole.
    // Sampled in full and meshed, they cost as much as the ones that
    // have. This proves many of them empty first, from a lattice every few
    // voxels over the chunk's sample box: every sample lies
    // within half a lattice cell's diagonal of a lattice point, so where
    // every lattice value has the same sign and is further from zero than
    // the field can change over that distance, no sample can cross it.
    // `probe` is scratch.
    bool certainly_empty(TerrainSampler& sampler, ChunkRequest const& request, vector<f32>& probe);
}
