#pragma once

#include "assets/handle.hpp"
#include "render/components.hpp"
#include "terrain/octree_lod.hpp"

#include <atomic>
#include <memory>

namespace encke
{
    class AssetManager;
    class Scene;
    class WorkerPool;
    struct MeshData;
}

namespace encke::terrain
{
    // Every PlanetTerrain body in a scene as an implicit octree of chunks,
    // chosen each frame from the camera: nodes appear as the camera nears
    // and merge as it leaves. Chunks are meshed on the worker pool nearest
    // the camera first, by a distance kept current while they wait; each
    // with surface becomes a mesh asset and a child entity of
    // its body at the chunk's corner, its vertices f32 metres from there.
    //
    // Swaps leave no holes: a node the camera has moved off stays drawn
    // until everything that replaces it is ready, then goes in the same
    // frame the replacements appear, and its mesh is released.
    //
    // Every chunk geomorphs toward its parent (Geomorph, geomorph_for), so
    // by the distance a swap happens the two draw the same surface, and each
    // chunk carries masks of which neighbours on screen are coarser or
    // finer, which close the seams between LODs. Both hold once the octree
    // has caught up with the camera; while meshing lags, a node kept on
    // screen past its time can still pop when it goes.
    //
    // Every body's surface map is baked on the pool as soon as the body is
    // seen, as urgently as the nearest chunk that would be shaded from it:
    // a chunk's priority is its distance, and no chunk from map_lod up is
    // nearer than map_priority. From orbit that is ahead of every chunk, and
    // on the ground behind the ones around the camera. Once it is baked,
    // chunks from settings.map_lod up
    // are shaded from it, and past impostor_distance times the hysteresis a
    // sphere shaded from it replaces the whole body, with no chunk meshed.
    // Coming back in, the chunks are meshed from that distance while the
    // sphere stays, and replace it together inside impostor_distance, once
    // all are ready: the same rule as any swap.
    //
    // Main thread only; completions run in the pool's drain(), and update()
    // goes after it and before Scene::update.
    //
    // In three files: octree.cpp chooses and swaps, octree_jobs.cpp meshes a
    // node on the pool, and octree_maps.cpp has the surface maps and the
    // impostor. What a body and a node hold is in octree_state.hpp.
    class TerrainOctree
    {
    public:
        explicit TerrainOctree(OctreeSettings const& settings);
        ~TerrainOctree();

        TerrainOctree(TerrainOctree const&)            = delete;
        TerrainOctree& operator=(TerrainOctree const&) = delete;

        void update(Scene& scene, AssetManager& assets, WorkerPool& pool);

        // Every body's surface map is baked, and it shows exactly the
        // leaves the camera wants, all meshed, or its impostor.
        bool idle() const;

        // Frozen, update() selects, submits and swaps nothing: what is on
        // screen stays, with its neighbour masks, however the camera moves.
        // For looking at seams from where the octree did not choose them.
        // Jobs already queued still finish and wait.
        void set_frozen(bool frozen) { frozen_ = frozen; }
        bool frozen() const { return frozen_; }

        // What its chunks are drawn with, once the first update has loaded
        // it: for the renderer. A chunk's own Renderable names only the
        // first, gravel.
        optional<TerrainPalette> const& palette() const { return palette_; }

        // What is on screen, over every body, and every mesh the octree holds,
        // on screen or waiting: for tests.
        vector<NodeKey>    displayed() const;
        vector<MeshHandle> meshes() const;

        // Every chunk on screen with surface drawn, with its body's entity
        // and terrain: for the debug view.
        void each_drawn(function<void(entt::entity body, BodyTerrain const& terrain, NodeKey const& key)> const& visit)
            const;

        // How many bodies are drawn as their impostor: for tests.
        u32 impostors_shown() const;

    private:
        struct Body;
        struct Node;
        struct Bake;
        struct JobStats;

        // -- octree.cpp --

        // Bodies and ground looks not yet known.
        void find_bodies(entt::registry& registry, WorkerPool& pool);

        // One body, seen from `eye`, body-relative.
        void update_body(std::shared_ptr<Body> const& body, entt::registry& registry, f64vec3 const& eye);

        // Takes a node off screen: its entity destroyed, its mesh released.
        // Returns whether it was on screen.
        bool hide(Node& node, entt::registry& registry);

        // Puts a ready leaf on screen, as an entity if it has a mesh.
        void show(Body const& body, NodeKey const& leaf, Node& node, entt::registry& registry) const;

        // Rewrites the Geomorph masks of every node on screen next to one of
        // `changed`, which came on or went off this frame.
        void update_neighbours(Body& body, entt::registry& registry, span<NodeKey const> changed) const;

        // -- octree_jobs.cpp --

        void submit(std::shared_ptr<Body> const& body, NodeKey const& key);
        // `wanted` is the flag of the node the job was submitted for. A node
        // of the same key made since, the first having gone with the
        // impostor, has another, and its own job.
        void complete(std::shared_ptr<Body> const& body, NodeKey const& key,
                      std::shared_ptr<std::atomic<bool>> const& wanted, std::shared_ptr<MeshData> const& data,
                      JobStats const& stats);

        // What is drawn, and where the jobs behind it went.
        static void log_settled(Body& body, size_t leaves);

        // -- octree_maps.cpp --

        // A body's surface map: from settings.map_cache if its file there
        // holds, and otherwise the six faces, one job each; the last to
        // finish lays out the atlas and writes the file, and finish_map
        // takes the atlas on the main thread.
        void bake_map(std::shared_ptr<Body> const& body);
        void bake_faces(std::shared_ptr<Body> const& body, std::shared_ptr<Bake> const& bake);
        void finish_map(Body& body, Bake& bake, entt::registry& registry);

        // A displayed chunk takes the body's map if it is coarse enough.
        void give_map(Body const& body, NodeKey const& key, Node const& node, entt::registry& registry) const;

        void show_impostor(Body& body, entt::registry& registry);
        void hide_impostor(Body& body, entt::registry& registry);

        OctreeSettings                settings_;
        vector<std::shared_ptr<Body>> bodies_;
        optional<TerrainPalette>      palette_;
        bool                          frozen_ = false;

        // The ground sets' far-off looks, measured once for every body's map
        // on the pool; null until then.
        std::shared_ptr<GroundLook const> ground_look_;
        bool                              measuring_ = false;

        // The sphere every impostor is drawn over, sized per body; added on
        // first use.
        MeshHandle impostor_mesh_;

        // Set by update(), for completions and resubmissions; main thread.
        AssetManager*   assets_   = nullptr;
        WorkerPool*     pool_     = nullptr;
        entt::registry* registry_ = nullptr;
    };
}
