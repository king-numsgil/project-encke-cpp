#include "core/pch.hpp"

#include "terrain/octree_state.hpp"

#include "assets/asset_manager.hpp"
#include "core/log.hpp"
#include "platform/worker_pool.hpp"
#include "world/transform.hpp"

#include <algorithm>
#include <cmath>

// A body from far off: its surface map, baked or read, and the impostor.
namespace encke::terrain
{
    void TerrainOctree::bake_map(std::shared_ptr<Body> const& body)
    {
        body->map_started = true;
        body->map_since   = Clock::now();

        auto const bake = std::make_shared<Bake>();
        if (settings_.map_cache.empty())
        {
            bake_faces(body, bake);
            return;
        }

        // From the cache if its file is this terrain's by this code; the
        // canaries are a few rows' bake, and stay with the bake to head the
        // file it writes otherwise. Ahead of every chunk: it is a few
        // rows and a read, and behind the chunks underfoot a map already on
        // disk would wait as long as a bake.
        std::shared_ptr<GroundLook const> look   = ground_look_;
        SurfaceMapLayout const            layout = settings_.map_layout;
        pool_->submit([this, body, bake, look, layout, directory = settings_.map_cache](u32) -> WorkerPool::Completion {
            bake->key      = surface_map_key(*body->terrain, *look, layout);
            bake->canaries = bake_canaries(*body->terrain, *look, layout);
            bake->file     = surface_map_file(directory, bake->key);
            if (load_surface_map(bake->file, bake->key, bake->canaries, layout, bake->albedo, bake->surface))
            {
                bake->cached = true;
                return [this, body, bake] { finish_map(*body, *bake, *registry_); };
            }
            return [this, body, bake] { bake_faces(body, bake); };
        }, std::make_shared<std::atomic<f64>>(0.0));
    }

    void TerrainOctree::bake_faces(std::shared_ptr<Body> const& body, std::shared_ptr<Bake> const& bake)
    {
        std::shared_ptr<GroundLook const> look     = ground_look_;
        SurfaceMapLayout const            layout   = settings_.map_layout;
        auto const                        priority = std::make_shared<std::atomic<f64>>(map_priority(*body->terrain, settings_));
        for (u32 face = 0; face < 6; ++face)
        {
            pool_->submit([this, body, bake, look, layout, face](u32) -> WorkerPool::Completion {
                Clock::time_point const start = Clock::now();
                bake_face(*body->terrain, *look, layout, face, bake->tiles[face]);
                bake->seconds[face] = std::chrono::duration<f64>(Clock::now() - start).count();
                // The last face lays out the atlas, off the main thread; the
                // decrement orders every other face's writes before it.
                if (bake->left.fetch_sub(1, std::memory_order_acq_rel) != 1)
                {
                    return {};
                }
                assemble_atlas(bake->tiles, layout, bake->albedo, bake->surface);
                bake->tiles = {};
                if (!bake->file.empty())
                {
                    save_surface_map(bake->file, bake->key, bake->canaries, layout, bake->albedo, bake->surface);
                }
                return [this, body, bake] { finish_map(*body, *bake, *registry_); };
            }, priority);
        }
    }

    void TerrainOctree::finish_map(Body& body, Bake& bake, entt::registry& registry)
    {
        u32 const width  = bake.albedo.width;
        u32 const height = bake.albedo.height;
        string const name = "surface map " + std::to_string(entt::to_integral(body.entity));

        MaterialAsset material{
            .name       = name,
            .generation = 0,
            .state      = AssetState::Ready,
            .albedo     = assets_->add_texture(name + " albedo", TextureEncoding::Srgb, std::move(bake.albedo)),
            .normal     = TextureHandle{},
            .orm        = assets_->add_texture(name + " surface", TextureEncoding::Linear, std::move(bake.surface)),
            .emission   = TextureHandle{},
            .second_uv_occlusion = TextureHandle{},
            .cutout     = nullopt,
            .tiling     = false,
            .tile       = f32vec2{1.0f},
        };
        body.map = assets_->add_material(std::move(material));

        f64 faces = 0.0;
        for (f64 const seconds : bake.seconds)
        {
            faces += seconds;
        }
        f64 const since = std::chrono::duration<f64, std::milli>(Clock::now() - body.map_since).count();
        if (bake.cached)
        {
            log::info("terrain: surface map from %s, %ux%u, %.1f ms since asked", bake.file.filename().string().c_str(),
                      width, height, since);
        }
        else
        {
            log::info("terrain: surface map baked, %ux%u, %.1f ms since asked, %.1f ms over its six faces", width,
                      height, since, faces * 1000.0);
        }

        // The coarse chunks already on screen take it now.
        for (auto const& [key, node] : body.nodes)
        {
            give_map(body, key, node, registry);
        }
    }

    void TerrainOctree::give_map(Body const& body, NodeKey const& key, Node const& node, entt::registry& registry) const
    {
        if (!body.map || node.entity == entt::null || key.lod < settings_.map_lod)
        {
            return;
        }
        registry.emplace_or_replace<BodyMap>(node.entity, BodyMap{
                                                              .material = body.map,
                                                              .corner   = f32vec3{f64vec3{key.origin} * body.terrain->base_voxel_size},
                                                              .radius   = static_cast<f32>(body.terrain->radius),
                                                              .height   = f32vec2{map_height_range(*body.terrain)},
                                                              .impostor = false,
                                                          });
    }

    void TerrainOctree::show_impostor(Body& body, entt::registry& registry)
    {
        // A UV sphere's facets lie inside the sphere through its vertices,
        // by at most the cosine of half a slice and half a stack; scaled out
        // by both, it covers the sphere it stands for, raised to the highest
        // ground, which the impostor's depth never comes in front of.
        constexpr u32 kSlices = 64;
        constexpr u32 kStacks = 32;
        constexpr f64 kPi     = 3.14159265358979323846;
        if (!impostor_mesh_)
        {
            MeshData data;
            build_sphere(data.vertices, data.indices, kSlices, kStacks);
            impostor_mesh_ = assets_->add_mesh("impostor sphere", std::move(data));
        }
        f64vec2 const height  = map_height_range(*body.terrain);
        f64 const     highest = body.terrain->radius + std::max(height.x + height.y, 0.0);
        f64 const     cover   = 1.0 / (std::cos(kPi / kSlices) * std::cos(kPi / kStacks));

        body.impostor = registry.create();
        registry.emplace<Transform>(body.impostor, Transform{
                                                       .position = f64vec3{0.0},
                                                       .rotation = f64quat{1.0, 0.0, 0.0, 0.0},
                                                       .scale    = f32vec3{static_cast<f32>(2.0 * highest * cover)},
                                                       .parent   = body.entity,
                                                   });
        registry.emplace<Renderable>(body.impostor, Renderable{
                                                        .mesh      = impostor_mesh_,
                                                        .material  = body.map,
                                                        .albedo    = f32vec3{1.0f},
                                                        .roughness = 1.0f,
                                                        .emissive  = f32vec3{0.0f},
                                                        .metallic  = 0.0f,
                                                    });
        registry.emplace<BodyMap>(body.impostor, BodyMap{
                                                     .material = body.map,
                                                     .corner   = f32vec3{0.0f},
                                                     .radius   = static_cast<f32>(body.terrain->radius),
                                                     .height   = f32vec2{height},
                                                     .impostor = true,
                                                 });
        body.impostor_shown = true;
    }

    void TerrainOctree::hide_impostor(Body& body, entt::registry& registry)
    {
        if (body.impostor != entt::null)
        {
            registry.destroy(body.impostor);
            body.impostor = entt::null;
        }
        body.impostor_shown = false;
    }
}
