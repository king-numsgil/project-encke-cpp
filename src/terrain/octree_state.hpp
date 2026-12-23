#pragma once

#include "render/pixels.hpp"
#include "terrain/octree.hpp"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <unordered_map>

// What TerrainOctree holds of each body and node, private to its sources.
namespace encke::terrain
{
    using Clock = std::chrono::steady_clock;

    struct TerrainOctree::Node
    {
        // Meshed; with no mesh when the chunk turned out to have no surface.
        bool ready     = false;
        // In the scene: its entity, if it has a mesh, exists.
        bool displayed = false;

        MeshHandle   mesh;
        entt::entity entity   = entt::null;
        u64          vertices = 0;

        // Read by the node's job before it starts, so one the camera has
        // moved off is skipped.
        std::shared_ptr<std::atomic<bool>> wanted;

        // The pool's order among queued jobs: metres from the camera,
        // rewritten every frame, so the nearest chunk now is meshed next. An
        // unwanted node's is below every distance, so its skip is quick and
        // frees its slot in the queue.
        std::shared_ptr<std::atomic<f64>> priority;
    };

    // What one meshing job did and where its time went, for the settle log.
    struct TerrainOctree::JobStats
    {
        enum class Outcome : u32
        {
            Skipped,        // unwanted before it started
            ProbedEmpty,    // certainly_empty said so
            SampledEmpty,   // sampled in full, and no surface
            Meshed,
        };

        Outcome     outcome = Outcome::Skipped;
        LayerTiming probe{};
        LayerTiming chunk{};
        LayerTiming climate{};
        f64         total = 0.0;
    };

    // Jobs at one LOD since the body last settled.
    struct LodStats
    {
        array<u32, 4> jobs{};
        LayerTiming   probe{};
        LayerTiming   chunk{};
        LayerTiming   climate{};
        f64           total = 0.0;
    };

    struct TerrainOctree::Body
    {
        entt::entity                       entity = entt::null;
        std::shared_ptr<BodyTerrain const> terrain;

        // The main thread's, for cull tests.
        std::unique_ptr<TerrainSampler> planner;

        // One per worker, made on first use by that worker alone.
        vector<std::unique_ptr<TerrainSampler>> samplers;

        // Main thread from here down.
        std::unordered_map<NodeKey, bool, NodeKeyHash> may_have_surface;
        std::unordered_map<NodeKey, Node, NodeKeyHash> nodes;
        u32                                            in_flight = 0;

        // The surface map: its faces submitted, and once baked, the material
        // holding it. The impostor's entity exists while it is shown.
        bool              map_started = false;
        Clock::time_point map_since;
        MaterialHandle    map;
        bool              impostor_shown = false;
        entt::entity      impostor       = entt::null;

        bool              settled = false;
        Clock::time_point busy_since;
        array<LodStats, 32> stats{};

        TerrainSampler& sampler(u32 worker)
        {
            if (!samplers[worker])
            {
                samplers[worker] = std::make_unique<TerrainSampler>(*terrain);
            }
            return *samplers[worker];
        }
    };

    struct TerrainOctree::Bake
    {
        array<SurfaceTile, 6> tiles;
        // Each face's own seconds, written by its job.
        array<f64, 6>         seconds{};
        std::atomic<u32>      left{6};
        Pixels                albedo;
        Pixels                surface;

        // With a cache directory: the map's file, key and canaries, and
        // whether the atlases came from the file.
        std::filesystem::path file;
        u64                   key = 0;
        vector<u8>            canaries;
        bool                  cached = false;
    };
}
