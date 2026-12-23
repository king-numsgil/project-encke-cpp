#pragma once

#include "render/components.hpp"
#include "terrain/chunk_grid.hpp"
#include "terrain/surface_map.hpp"

#include <filesystem>

// Which chunks a camera wants, and what each LOD does by distance.
namespace encke::terrain
{
    struct OctreeSettings
    {
        u32 finest_lod   = 0;
        // A node splits while the camera is within this many of its edges of
        // it, so a leaf's voxels cover about the same angle wherever it is.
        f64 split_factor = 2.0;
        f64 cull_factor  = 1.5;

        // Each body's surface map: its resolution, the LOD from which chunks
        // are shaded from it, and how much further out than
        // impostor_distance the impostor takes over, so it does not flicker
        // back and forth across one distance.
        SurfaceMapLayout map_layout{};
        u32              map_lod             = 16;
        f64              impostor_hysteresis = 1.25;

        // Where baked surface maps are kept between runs (surface_map.hpp);
        // empty, every run bakes.
        std::filesystem::path map_cache{};
    };

    // Past this distance from a body's centre no root node would split, so
    // the octree shows the eight roots and nothing finer: (k + sqrt 3) root
    // edges, since every root touches the centre and reaches sqrt 3 edges
    // from it. The impostor replaces the roots from here out.
    f64 impostor_distance(BodyTerrain const& terrain, OctreeSettings const& settings);

    // The nearest a chunk at settings.map_lod or coarser is to the camera,
    // since a node splits within split_factor of its edges: the bake's
    // priority on the pool, which orders chunks by distance.
    f64 map_priority(BodyTerrain const& terrain, OctreeSettings const& settings);

    // The coarsest LOD: the least whose chunk edge reaches from the centre
    // past the bounding radius, so eight chunks cover the body.
    u32 root_lod(BodyTerrain const& terrain);

    // The distances over which a chunk at `lod` morphs toward its parent,
    // with its extent and voxel; no neighbours marked.
    //
    // A node splits within split_factor k of its edges, E, so a leaf's
    // parent replaces it once the camera is 2kE from the parent: every
    // vertex of the leaf is then at least that far, less the voxel its
    // apron vertices reach outside the chunk. The morph ends a voxel short
    // of that, for the frame the camera moves before the octree follows, and
    // the swap shows nothing. It starts at (k + 1)E, past which a finer
    // neighbour is rare; within kE the chunk would itself have split, so at
    // the finest LOD, which never does, it starts there. The root never
    // merges and never morphs.
    Geomorph geomorph_for(BodyTerrain const& terrain, u32 lod, OctreeSettings const& settings);

    // The leaves for a camera at `camera`, body-relative: the nodes the
    // descent stops at, splitting from the eight roots while the camera is
    // near and the finest LOD is not reached, and skipping every node
    // `may_have_surface` rejects, with everything inside it. Disjoint, and
    // between them they hold every chunk of surface.
    //
    // `clearance` is a distance no surface is nearer the camera than; a node
    // counts as at least that far. A chunk's box can reach far closer than
    // the surface inside it, most of all from above, and splitting it for
    // that meshes children that are drawn fully morphed back to it.
    vector<NodeKey> select_leaves(BodyTerrain const& terrain, f64vec3 const& camera, OctreeSettings const& settings,
                                  function<bool(NodeKey const&)> const& may_have_surface, f64 clearance = 0.0);

    // A distance from `camera` within which there is no surface: its field
    // value over the Lipschitz bound the cull trusts. Zero inside.
    f64 surface_clearance(TerrainSampler& sampler, f64vec3 const& camera, OctreeSettings const& settings);
}
