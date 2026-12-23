#include "core/pch.hpp"

#include "terrain/octree_state.hpp"

#include "assets/asset_manager.hpp"
#include "core/log.hpp"
#include "platform/worker_pool.hpp"
#include "render/scene.hpp"
#include "terrain/chunk_mesh.hpp"
#include "terrain/ground.hpp"
#include "terrain/planet.hpp"
#include "world/transform.hpp"

#include <algorithm>
#include <unordered_set>

// Choosing each body's nodes from the camera, and swapping them on screen.
namespace encke::terrain
{
    namespace
    {
        // The bit for the neighbour at `offset`, each component -1 to 1, as
        // Geomorph's masks number them.
        u32 neighbour_bit(i64vec3 const& offset)
        {
            return 1u << static_cast<u32>((offset.x + 1) + 3 * (offset.y + 1) + 9 * (offset.z + 1));
        }
    }

    TerrainOctree::TerrainOctree(OctreeSettings const& settings)
        : settings_(settings)
    {
    }

    TerrainOctree::~TerrainOctree() = default;

    bool TerrainOctree::hide(Node& node, entt::registry& registry)
    {
        bool const was_displayed = node.displayed;
        if (node.entity != entt::null)
        {
            registry.destroy(node.entity);
            node.entity = entt::null;
        }
        if (node.mesh)
        {
            assets_->release_mesh(node.mesh);
            node.mesh = MeshHandle{};
        }
        node.displayed = false;
        return was_displayed;
    }

    void TerrainOctree::show(Body const& body, NodeKey const& leaf, Node& node, entt::registry& registry) const
    {
        if (node.mesh)
        {
            BodyTerrain const& terrain = *body.terrain;

            node.entity = registry.create();
            registry.emplace<Transform>(node.entity, Transform{
                                                         .position = f64vec3{leaf.origin} * terrain.base_voxel_size,
                                                         .parent   = body.entity,
                                                     });
            registry.emplace<Renderable>(node.entity, Renderable{
                                                          .mesh      = node.mesh,
                                                          .material  = palette_->materials[0],
                                                          .albedo    = f32vec3{1.0f},
                                                          .roughness = 1.0f,
                                                          .metallic  = 1.0f,
                                                      });
            Geomorph geomorph = geomorph_for(terrain, leaf.lod, settings_);
            f64vec3 const corner = f64vec3{leaf.origin} * terrain.base_voxel_size;
            geomorph.period_offset = f32vec3{corner - glm::floor(corner / kUvPeriod) * kUvPeriod};
            f64vec3 const centre =
                glm::abs(corner + f64vec3{0.5 * static_cast<f64>(geomorph.extent)});
            geomorph.face = centre.x >= centre.y && centre.x >= centre.z ? 0u : (centre.y >= centre.z ? 1u : 2u);
            registry.emplace<Geomorph>(node.entity, geomorph);
            give_map(body, leaf, node, registry);
        }
        node.displayed = true;
    }

    void TerrainOctree::update_neighbours(Body& body, entt::registry& registry, span<NodeKey const> changed) const
    {
        auto const shown = [&](NodeKey const& key) {
            auto const found = body.nodes.find(key);
            return found != body.nodes.end() && found->second.displayed;
        };
        auto const any_child_shown = [&](NodeKey const& key) {
            if (key.lod == 0)
            {
                return false;
            }
            i64 const half = extent_of(key.lod - 1);
            for (i64 z = 0; z < 2; ++z)
            {
                for (i64 y = 0; y < 2; ++y)
                {
                    for (i64 x = 0; x < 2; ++x)
                    {
                        if (shown(NodeKey{.lod = key.lod - 1, .origin = key.origin + i64vec3{x, y, z} * half}))
                        {
                            return true;
                        }
                    }
                }
            }
            return false;
        };
        auto const each_neighbour = [](NodeKey const& key, auto const& visit) {
            i64 const extent = extent_of(key.lod);
            for (i64 z = -1; z <= 1; ++z)
            {
                for (i64 y = -1; y <= 1; ++y)
                {
                    for (i64 x = -1; x <= 1; ++x)
                    {
                        i64vec3 const offset{x, y, z};
                        if (offset != i64vec3{0})
                        {
                            visit(offset, NodeKey{.lod = key.lod, .origin = key.origin + offset * extent});
                        }
                    }
                }
            }
        };

        // Neighbours on screen differ by at most one LOD once the octree has
        // settled, so a changed node's neighbours are at its LOD, one
        // coarser, or one finer.
        std::unordered_set<NodeKey, NodeKeyHash> affected;
        for (NodeKey const& key : changed)
        {
            if (shown(key))
            {
                affected.insert(key);
            }
            each_neighbour(key, [&](i64vec3 const&, NodeKey const& near) {
                if (shown(near))
                {
                    affected.insert(near);
                }
                if (NodeKey const parent = parent_of(near); shown(parent))
                {
                    affected.insert(parent);
                }
                if (near.lod > 0)
                {
                    i64 const half = extent_of(near.lod - 1);
                    for (i64 z = 0; z < 2; ++z)
                    {
                        for (i64 y = 0; y < 2; ++y)
                        {
                            for (i64 x = 0; x < 2; ++x)
                            {
                                NodeKey const child{.lod = near.lod - 1, .origin = near.origin + i64vec3{x, y, z} * half};
                                if (shown(child))
                                {
                                    affected.insert(child);
                                }
                            }
                        }
                    }
                }
            });
        }

        for (NodeKey const& key : affected)
        {
            Node const& node = body.nodes.at(key);
            if (node.entity == entt::null)
            {
                continue;
            }

            u32 coarser = 0;
            u32 finer   = 0;
            each_neighbour(key, [&](i64vec3 const& offset, NodeKey const& near) {
                if (shown(near))
                {
                    return;
                }
                if (shown(parent_of(near)))
                {
                    coarser |= neighbour_bit(offset);
                }
                else if (any_child_shown(near))
                {
                    finer |= neighbour_bit(offset);
                }
            });

            Geomorph& geomorph = registry.get<Geomorph>(node.entity);
            geomorph.coarser   = coarser;
            geomorph.finer     = finer;
        }
    }

    void TerrainOctree::find_bodies(entt::registry& registry, WorkerPool& pool)
    {
        for (auto const [entity, planet] : registry.view<PlanetTerrain const>().each())
        {
            if (std::ranges::none_of(bodies_, [entity](std::shared_ptr<Body> const& body) { return body->entity == entity; }))
            {
                auto body     = std::make_shared<Body>();
                body->entity  = entity;
                body->terrain = planet.terrain;
                body->planner = std::make_unique<TerrainSampler>(*planet.terrain);
                body->samplers.resize(pool.size());
                body->busy_since = Clock::now();
                bodies_.push_back(std::move(body));
            }
        }

        // The ground sets' looks, once, which every body's map needs, as
        // urgent as the first body's map.
        if (!ground_look_ && !measuring_ && !bodies_.empty())
        {
            measuring_ = true;
            pool.submit([this](u32) -> WorkerPool::Completion {
                auto look = std::make_shared<GroundLook const>(measure_ground());
                return [this, look] { ground_look_ = look; };
            }, std::make_shared<std::atomic<f64>>(map_priority(*bodies_.front()->terrain, settings_)));
        }
    }

    void TerrainOctree::update(Scene& scene, AssetManager& assets, WorkerPool& pool)
    {
        assets_   = &assets;
        pool_     = &pool;
        registry_ = &scene.registry;
        entt::registry& registry = scene.registry;

        // One palette for every body until bodies name their own.
        if (!palette_.has_value())
        {
            TerrainPalette palette{};
            span<GroundSet const, kGroundSetCount> const sets = ground_sets();
            for (size_t index = 0; index < sets.size(); ++index)
            {
                palette.materials[index] = assets.load_ambientcg(sets[index].name, f32vec2{sets[index].tile});
                palette.albedo[index]    = sets[index].albedo;
                palette.roughness[index] = sets[index].roughness;
            }
            palette_ = palette;
        }

        if (frozen_)
        {
            return;
        }

        find_bodies(registry, pool);

        WorldTransform const* const camera = registry.try_get<WorldTransform>(scene.camera);
        if (camera == nullptr)
        {
            return;
        }

        for (std::shared_ptr<Body> const& body : bodies_)
        {
            if (ground_look_ && !body->map_started)
            {
                bake_map(body);
            }

            WorldTransform const* const frame = registry.try_get<WorldTransform>(body->entity);
            if (frame == nullptr)
            {
                continue;
            }
            update_body(body, registry, glm::inverse(frame->rotation) * (camera->position - frame->position));
        }
    }

    void TerrainOctree::update_body(std::shared_ptr<Body> const& body, entt::registry& registry, f64vec3 const& eye)
    {
        BodyTerrain const& terrain = *body->terrain;

        // Far enough out that no root would split, and then some: the
        // impostor alone, and no chunk kept or meshed.
        f64 const distance = glm::length(eye);
        f64 const leave    = impostor_distance(terrain, settings_);
        f64 const enter    = leave * settings_.impostor_hysteresis;
        if (body->map && !body->impostor_shown && distance > enter)
        {
            show_impostor(*body, registry);
        }
        if (body->impostor_shown && distance > enter)
        {
            for (auto& [key, node] : body->nodes)
            {
                node.wanted->store(false);
                node.priority->store(-1.0, std::memory_order_relaxed);
                hide(node, registry);
            }
            body->nodes.clear();

            bool const settled = body->in_flight == 0;
            if (settled && !body->settled)
            {
                log::info("terrain: settled on the impostor");
            }
            body->settled = settled;
            return;
        }

        vector<NodeKey> const leaves = select_leaves(terrain, eye, settings_, [&](NodeKey const& key) {
            auto const [known, added] = body->may_have_surface.try_emplace(key, false);
            if (added)
            {
                known->second = chunk_may_have_surface(*body->planner, key.origin, key.lod, settings_.cull_factor);
            }
            return known->second;
        }, surface_clearance(*body->planner, eye, settings_));
        std::unordered_set<NodeKey, NodeKeyHash> const target(leaves.begin(), leaves.end());

        for (auto& [key, node] : body->nodes)
        {
            bool const wanted = target.contains(key);
            node.wanted->store(wanted);
            node.priority->store(wanted ? distance_to(terrain, key, eye) : -1.0, std::memory_order_relaxed);
        }

        // New leaves. The pool orders them, and everything already
        // queued, by distance from the camera as it stands when a worker
        // frees up.
        for (NodeKey const& leaf : leaves)
        {
            if (body->nodes.contains(leaf))
            {
                continue;
            }
            body->nodes.emplace(leaf, Node{
                                          .ready     = false,
                                          .displayed = false,
                                          .mesh      = MeshHandle{},
                                          .entity    = entt::null,
                                          .vertices  = 0,
                                          .wanted    = std::make_shared<std::atomic<bool>>(true),
                                          .priority  = std::make_shared<std::atomic<f64>>(distance_to(terrain, leaf, eye)),
                                      });
            submit(body, leaf);
            if (body->settled)
            {
                body->settled    = false;
                body->busy_since = Clock::now();
            }
        }

        // Coming back in with the impostor on screen: the leaves are
        // meshed from `enter` on, and replace it all at once inside
        // `leave`, when every one is ready.
        if (body->impostor_shown)
        {
            bool const all_ready = std::ranges::all_of(leaves, [&](NodeKey const& leaf) {
                return body->nodes.at(leaf).ready;
            });
            if (distance > leave || !all_ready)
            {
                std::erase_if(body->nodes, [&](auto& entry) {
                    auto& [key, node] = entry;
                    if (target.contains(key) || !node.ready)
                    {
                        return false;
                    }
                    hide(node, registry);
                    return true;
                });
                body->settled = body->in_flight == 0 && all_ready;
                return;
            }
            hide_impostor(*body, registry);
        }

        auto const displayed_ancestor = [&](NodeKey key) -> optional<NodeKey> {
            u32 const root = root_lod(terrain);
            while (key.lod < root)
            {
                key = parent_of(key);
                auto const found = body->nodes.find(key);
                if (found != body->nodes.end() && found->second.displayed)
                {
                    return key;
                }
            }
            return nullopt;
        };

        // For each node on screen, how many of the leaves inside it are
        // still being meshed. Nodes on screen never overlap, so a leaf has
        // at most one displayed ancestor.
        std::unordered_map<NodeKey, u32, NodeKeyHash> pending_under;
        for (NodeKey const& leaf : leaves)
        {
            if (!body->nodes.at(leaf).ready)
            {
                if (optional<NodeKey> const above = displayed_ancestor(leaf))
                {
                    ++pending_under[*above];
                }
            }
        }

        // Nodes that came on or went off this frame: their neighbours'
        // Geomorph masks change.
        vector<NodeKey> changed;

        // Off a node the camera no longer wants once what replaces it is
        // ready: its target ancestor when merging, every leaf inside it
        // when splitting.
        auto const hide_node = [&](NodeKey const& key, Node& node) {
            if (hide(node, registry))
            {
                changed.push_back(key);
            }
        };

        vector<NodeKey> retire;
        for (auto& [key, node] : body->nodes)
        {
            if (!node.displayed || target.contains(key))
            {
                continue;
            }
            optional<NodeKey> target_above;
            for (NodeKey above = key; above.lod < root_lod(terrain);)
            {
                above = parent_of(above);
                if (target.contains(above))
                {
                    target_above = above;
                    break;
                }
            }
            bool const covered = target_above.has_value()
                                     ? body->nodes.at(*target_above).ready
                                     : !pending_under.contains(key);
            if (covered)
            {
                retire.push_back(key);
            }
        }
        for (NodeKey const& key : retire)
        {
            hide_node(key, body->nodes.at(key));
            body->nodes.erase(key);
        }

        // On with every ready leaf nothing coarser still covers.
        for (NodeKey const& leaf : leaves)
        {
            Node& node = body->nodes.at(leaf);
            if (!node.ready || node.displayed || displayed_ancestor(leaf).has_value())
            {
                continue;
            }
            show(*body, leaf, node, registry);
            changed.push_back(leaf);
        }

        // Meshed but never shown, and no longer wanted.
        std::erase_if(body->nodes, [&](auto& entry) {
            auto& [key, node] = entry;
            if (target.contains(key) || !node.ready || node.displayed)
            {
                return false;
            }
            hide_node(key, node);
            return true;
        });

        update_neighbours(*body, registry, changed);

        // Settled: exactly the leaves on screen, nothing in flight.
        bool const settled =
            body->in_flight == 0 &&
            std::ranges::all_of(leaves, [&](NodeKey const& leaf) { return body->nodes.at(leaf).displayed; }) &&
            std::ranges::all_of(body->nodes, [&](auto const& entry) { return target.contains(entry.first); });

        if (settled && !body->settled)
        {
            log_settled(*body, leaves.size());
        }
        body->settled = settled;
    }

    vector<NodeKey> TerrainOctree::displayed() const
    {
        vector<NodeKey> keys;
        for (std::shared_ptr<Body> const& body : bodies_)
        {
            for (auto const& [key, node] : body->nodes)
            {
                if (node.displayed)
                {
                    keys.push_back(key);
                }
            }
        }
        return keys;
    }

    void TerrainOctree::each_drawn(
        function<void(entt::entity body, BodyTerrain const& terrain, NodeKey const& key)> const& visit) const
    {
        for (std::shared_ptr<Body> const& body : bodies_)
        {
            for (auto const& [key, node] : body->nodes)
            {
                if (node.displayed && node.entity != entt::null)
                {
                    visit(body->entity, *body->terrain, key);
                }
            }
        }
    }

    vector<MeshHandle> TerrainOctree::meshes() const
    {
        vector<MeshHandle> handles;
        for (std::shared_ptr<Body> const& body : bodies_)
        {
            for (auto const& [key, node] : body->nodes)
            {
                if (node.mesh)
                {
                    handles.push_back(node.mesh);
                }
            }
        }
        return handles;
    }

    bool TerrainOctree::idle() const
    {
        return !bodies_.empty() && std::ranges::all_of(bodies_, [](std::shared_ptr<Body> const& body) {
                   return body->settled && static_cast<bool>(body->map);
               });
    }

    u32 TerrainOctree::impostors_shown() const
    {
        return static_cast<u32>(std::ranges::count_if(bodies_, [](std::shared_ptr<Body> const& body) {
            return body->impostor_shown;
        }));
    }
}
