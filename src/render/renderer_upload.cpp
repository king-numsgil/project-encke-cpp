#include "core/pch.hpp"

#include "render/renderer.hpp"

#include "config/render.hpp"
#include "config/render_sizes.hpp"
#include "config/shadow_sizes.hpp"
#include "config/terrain_sizes.hpp"
#include "core/log.hpp"
#include "render/commands.hpp"
#include "render/exposure.hpp"
#include "render/gpu_types.hpp"
#include "render/instrument_atlas.hpp"
#include "render/scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

// The CPU's half of a frame: the scene, extracted once, into the buffers its
// passes read.
namespace encke
{
    namespace
    {
        using config::kClustersX;
        using config::kClustersY;
        using config::kClustersZ;
        using config::kMaxLightsPerCluster;
        using config::kMaxObjects;

        // The Halton sequence's `index`th point in `base`, in [0, 1).
        f64 halton(u32 index, u32 base)
        {
            f64 result   = 0.0;
            f64 fraction = 1.0;
            while (index > 0)
            {
                fraction /= static_cast<f64>(base);
                result += fraction * static_cast<f64>(index % base);
                index /= base;
            }
            return result;
        }

        // The sensor as the view screens need it: at the sensor, looking
        // along the middle of what they show in its frame, and wide enough
        // through a projection of `aspect` for every direction any of them
        // shows. In that frame +X is the viewer's left and +Z ahead; the
        // camera looks down its -Z with +X to the right, so it is the frame
        // turned half round +Y after pitching up to the middle elevation.
        // `screens` is not empty.
        CameraView sensor_camera(SensorFeed const& feed, span<ViewScreen const> screens, f64 aspect)
        {
            constexpr f64 kPi = 3.14159265358979323846;

            f64 low  = screens.front().elevation_low;
            f64 high = screens.front().elevation_high;
            for (ViewScreen const& screen : screens)
            {
                low  = std::min(low, screen.elevation_low);
                high = std::max(high, screen.elevation_high);
            }
            f64 const     pitch = 0.5 * (low + high);
            f64quat const turn  = glm::angleAxis(kPi, f64vec3{0.0, 1.0, 0.0}) *
                                 glm::angleAxis(pitch, f64vec3{1.0, 0.0, 0.0});
            f64quat const into_camera = glm::inverse(turn);

            // A screen's edges bound what it shows, so the widest tangents
            // through the camera are found along them.
            constexpr u32 kSteps = 32;
            f64vec2       reach{0.0};
            auto const    widen = [&](f64 azimuth, f64 elevation) {
                f64vec3 const d{std::sin(azimuth) * std::cos(elevation), std::sin(elevation),
                                std::cos(azimuth) * std::cos(elevation)};
                f64vec3 const c = into_camera * d;
                reach = glm::max(reach, glm::abs(f64vec2{c.x, c.y} / -c.z));
            };
            for (ViewScreen const& screen : screens)
            {
                for (u32 step = 0; step <= kSteps; ++step)
                {
                    f64 const t         = static_cast<f64>(step) / static_cast<f64>(kSteps);
                    f64 const azimuth   = screen.azimuth * (1.0 - 2.0 * t);
                    f64 const elevation = screen.elevation_low + (screen.elevation_high - screen.elevation_low) * t;
                    widen(azimuth, screen.elevation_low);
                    widen(azimuth, screen.elevation_high);
                    widen(screen.azimuth, elevation);
                    widen(-screen.azimuth, elevation);
                }
            }
            f64 const vertical = std::max(reach.y, reach.x / aspect);

            return CameraView{
                .position    = feed.position,
                .orientation = feed.rotation * turn,
                .lens        = Camera{.vertical_fov = 2.0 * std::atan(vertical), .near_plane = feed.lens.near_plane},
            };
        }
    }

    void Renderer::upload(Scene const& scene, AssetManager const& assets, VkExtent2D extent,
                          FrameResources& resources)
    {
        f64 const aspect = static_cast<f64>(extent.width) / static_cast<f64>(extent.height);

        // Everything below reads the list, not the scene's registry.
        extract(scene, assets, render_list_);
        CameraView const& camera = render_list_.camera;
        f64mat4 const     view   = camera.view();

        // Shadows are planned from the main camera, which every view shares.
        shadows_.upload(render_list_, assets, streamer_, aspect, frame_);
        atmosphere_.plan(render_list_.atmosphere);

        upload_terrain_palette(assets, resources);
        upload_debug_lines(view, resources);

        optional<ScreenUpload> const screen = upload_sensor(scene, assets, view, aspect);
        upload_view(main_, camera, scene, assets, screen.has_value() ? &*screen : nullptr);
    }

    void Renderer::upload_terrain_palette(AssetManager const& assets, FrameResources& resources)
    {
        // The terrain palette, each material resolved as an object's is: its
        // maps once every one has landed, its flat colour until then.
        if (!terrain_palette_.has_value())
        {
            return;
        }

        auto* const palette = static_cast<gpu::TerrainMaterial*>(resources.terrain.mapped());
        for (size_t index = 0; index < gpu::kTerrainMaterialCount; ++index)
        {
            u32vec4 textures{gpu::kNoTexture};
            f32     inverse_tile = 1.0f;
            if (MaterialAsset const* material = assets.material(terrain_palette_->materials[index]))
            {
                if (auto const live = streamer_.material_textures(*material, assets))
                {
                    textures = live->maps;
                }
                inverse_tile = 1.0f / material->tile.x;
            }
            gpu::TerrainMaterial const entry{
                .textures = textures,
                .params   = f32vec4{inverse_tile, terrain_palette_->albedo[index]},
                .surface  = f32vec4{terrain_palette_->roughness[index], 0.0f, 0.0f, 0.0f},
            };
            std::memcpy(&palette[index], &entry, sizeof(entry));
        }
    }

    void Renderer::upload_debug_lines(f64mat4 const& view, FrameResources& resources)
    {
        // Debug lines, in the main view: each end through the view in f64
        // before it narrows.
        debug_vertices_ = 0;
        if (debug_lines_ == nullptr || debug_lines_->empty())
        {
            return;
        }

        span<DebugLines::Line const> lines = debug_lines_->lines();
        if (lines.size() > config::kMaxDebugLines)
        {
            if (!debug_overflowed_)
            {
                log::warn("renderer: %zu debug lines, past the %u a frame holds; the rest are left out",
                          lines.size(), config::kMaxDebugLines);
                debug_overflowed_ = true;
            }
            lines = lines.first(config::kMaxDebugLines);
        }

        auto* const out = static_cast<gpu::DebugVertex*>(resources.debug_lines.mapped());
        auto const  end = [&](f64vec3 const& p, u32 colour) {
            return gpu::DebugVertex{.position = f32vec3{f64vec3{view * f64vec4{p, 1.0}}}, .colour = colour};
        };
        for (size_t index = 0; index < lines.size(); ++index)
        {
            gpu::DebugVertex const ends[2]{end(lines[index].a, lines[index].colour),
                                           end(lines[index].b, lines[index].colour)};
            std::memcpy(&out[2 * index], ends, sizeof(ends));
        }
        debug_vertices_ = static_cast<u32>(2 * lines.size());
    }

    optional<Renderer::ScreenUpload> Renderer::upload_sensor(Scene const& scene, AssetManager const& assets,
                                                             f64mat4 const& view, f64 aspect)
    {
        // The sensor, once for every view screen, when any of them is drawn,
        // in view and near: before the main view, whose frame then says how
        // to show it. Fitted to every screen, seen or not, so the picture
        // does not change as screens come into view. A sensor that skipped
        // frames starts again with nothing to reproject.
        CameraView const& camera = render_list_.camera;
        sensor_drawn_ = false;
        optional<ScreenUpload> screen;
        if (render_list_.sensor.has_value())
        {
            f64mat4 const projection = camera.projection(aspect);
            sensor_screens_.clear();
            bool wanted = false;
            for (RenderObject const& object : render_list_.objects)
            {
                if (!object.screen.has_value())
                {
                    continue;
                }
                sensor_screens_.push_back(*object.screen);

                GeometryPool::Range const* range = streamer_.mesh_range(object.renderable.mesh);
                f64vec3 const              centre{view * f64vec4{object.bounds_centre, 1.0}};
                bool const near = glm::length(object.bounds_centre - camera.position) - object.bounds_radius <=
                                  config::render().sensor.range;
                wanted = wanted || (range != nullptr && range->resident && near &&
                                    sphere_in_view(centre, object.bounds_radius, projection[0][0], projection[1][1]));
            }

            if (wanted)
            {
                SensorFeed const& feed = *render_list_.sensor;
                f64 const sensor_aspect =
                    static_cast<f64>(sensor_.extent.width) / static_cast<f64>(sensor_.extent.height);
                CameraView const sensor = sensor_camera(feed, sensor_screens_, sensor_aspect);
                if (!sensor_was_drawn_)
                {
                    sensor_.history_valid = false;
                    sensor_.previous_view.reset();
                    sensor_.previous_models.clear();
                }
                upload_view(sensor_, sensor, scene, assets, nullptr);

                // The symbols are a flown ship's; slower than the least speed
                // it heads nowhere worth marking.
                f32vec4 heading{0.0f};
                if (feed.velocity.has_value())
                {
                    f64 const speed = glm::length(*feed.velocity);
                    heading = speed > config::render().instruments.heading_min_speed
                                  ? f32vec4{f32vec3{glm::conjugate(feed.rotation) * (*feed.velocity / speed)}, 2.0f}
                                  : f32vec4{0.0f, 0.0f, 1.0f, 1.0f};
                }

                screen = ScreenUpload{
                    .projection = sensor.projection(sensor_aspect) * f64mat4{f64mat3{sensor.view()}} *
                                  f64mat4{glm::mat3_cast(feed.rotation)},
                    .velocity   = heading,
                };
                sensor_drawn_ = true;
            }
        }
        sensor_was_drawn_ = sensor_drawn_;
        return screen;
    }

    void Renderer::upload_view(RenderView& target, CameraView const& camera, Scene const& scene,
                               AssetManager const& assets, ScreenUpload const* screen)
    {
        config::Render const&           tuning   = config::render();
        config::Render::Exposure const& exposure = tuning.exposure;

        bool const         main      = &target == &main_;
        bool const         displays  = main && instruments_ != nullptr;
        VkExtent2D const   extent    = target.extent;
        ViewBuffers&       buffers   = target.buffers[frame_];
        FrameResources&    resources = frames_[frame_];
        ShadowPlan const&  shadow_plan = shadows_.plan();
        f64 const aspect = static_cast<f64>(extent.width) / static_cast<f64>(extent.height);

        // The first frame has no last one, so nothing has moved.
        f64mat4 const view                = camera.view();
        f64mat4 const projection          = camera.projection(aspect);
        f64mat4 const previous_view       = target.previous_view.value_or(view);
        f64mat4 const previous_projection = target.previous_view.has_value() ? target.previous_projection
                                                                             : projection;
        target.previous_view       = view;
        target.previous_projection = projection;

        // TAA's jitter: a Halton (2, 3) point within the pixel, restarting
        // with the history, as an NDC offset. Only this frame's rasterising
        // projection carries it, in the third column: last frame's, kept for
        // motion vectors, never does.
        f64vec2 jitter{0.0};
        u32     jitter_point = 0;
        u32vec2 history{0u};
        if (taa_)
        {
            if (!target.history_valid)
            {
                target.jitter_index = 0;
            }
            jitter_point    = target.jitter_index % tuning.taa.jitter_count;
            u32 const point = jitter_point + 1;
            jitter          = (f64vec2{halton(point, 2), halton(point, 3)} - 0.5) * 2.0 /
                     f64vec2{static_cast<f64>(extent.width), static_cast<f64>(extent.height)};
            ++target.jitter_index;

            target.history_write ^= 1u;
            history = u32vec2{target.history_sampled_handles[target.history_write ^ 1u],
                              target.history_storage_handles[target.history_write]};
        }
        f64mat4 jittered = projection;
        jittered[2][0]   = -jitter.x;
        jittered[2][1]   = -jitter.y;

        // The sky's reprojection: a direction through this frame's rotation
        // back to the world, through last frame's to its clip space.
        f64mat4 const sky_reprojection =
            previous_projection * f64mat4{f64mat3{previous_view}} * f64mat4{glm::transpose(f64mat3{view})};

        // Log-depth slice mapping: slice = log(d) * scale + bias, which puts
        // the clusters' near distance at 0 and their far one at kClustersZ.
        f32 const cluster_near = tuning.clusters.near;
        f32 const cluster_far  = tuning.clusters.far;
        f32 const log_ratio    = std::log(cluster_far / cluster_near);
        f32 const scale        = static_cast<f32>(kClustersZ) / log_ratio;
        f32 const bias         = -static_cast<f32>(kClustersZ) * std::log(cluster_near) / log_ratio;

        // Direction and strength of the star from where the camera is: the
        // whole scene is small against an astronomical unit, so one direction
        // and one illuminance serve every pixel. No star, no starlight.
        Starlight const star        = render_list_.star.value_or(Starlight{});
        f64vec3 const   sun_world   = star.direction;
        f64vec3 const   sun_view    = f64vec3{view * f64vec4{sun_world, 0.0}};
        f32 const       illuminance = static_cast<f32>(star.illuminance);

        // The environment's ground is a Lambertian plane lit by the star:
        // radiance albedo * E * cos(elevation) / pi, zero once the star sets.
        // No body, no environment: black, with the camera's up standing in.
        constexpr f64 kPi = 3.14159265358979323846;

        Surroundings const surroundings = render_list_.surroundings.value_or(Surroundings{
            .up = camera.orientation * f64vec3{0.0, 1.0, 0.0}, .ground_albedo = {}, .sky_fill = 0.0f,
            .altitude = 0.0});
        f64vec3 const up_world  = surroundings.up;
        f64vec3 const up_view   = glm::normalize(f64vec3{view * f64vec4{up_world, 0.0}});
        f64 const     sun_up    = std::max(glm::dot(up_world, sun_world), 0.0);
        f32vec3 const ground    = surroundings.ground_albedo * star.colour *
                                  static_cast<f32>(static_cast<f64>(illuminance) * sun_up / kPi);
        f32vec3 const sky       = ground * surroundings.sky_fill;

        // The planet's own light, away from it. The blur is the width of the
        // planet's disc at `reach` metres; capped, it is that at fewer.
        Planetlight const planet      = render_list_.planet.value_or(Planetlight{});
        f64vec3 const     planet_view = f64vec3{view * f64vec4{planet.direction, 0.0}};
        f64 const         planet_tan  =
            planet.sin_radius / std::sqrt(std::max(1.0 - planet.sin_radius * planet.sin_radius, 1e-9));
        f64 const planet_blur  = std::min(tuning.planetshine.shadow_reach * planet_tan, tuning.planetshine.shadow_blur);
        f64 const planet_reach = planet_tan > 0.0 ? planet_blur / planet_tan : 0.0;

        // One with air, when it is the air drawn, shines as it is drawn.
        bool const planet_air = render_list_.planet.has_value() && atmosphere_.drawn() &&
                                render_list_.atmosphere->centre == planet.centre;

        // The extract has already capped both at the buffers' sizes.
        u32 const light_count  = static_cast<u32>(render_list_.lights.size());
        u32 const object_count = static_cast<u32>(render_list_.objects.size());

        f32 const shadow_far = tuning.shadows.distance;

        // The atmosphere the camera sees.
        u32vec4 atmosphere_handles = atmosphere_.frame_handles(gpu::kNoAtmosphere);
        target.sky_view_drawn      = false;
        if (atmosphere_.drawn())
        {
            gpu::Atmosphere const air =
                atmosphere_.describe(*render_list_.atmosphere, surroundings, view, camera.position);
            target.sky_view_drawn = air.sky_view.y != 0u;
            std::memcpy(buffers.atmosphere.mapped(), &air, sizeof(air));
            atmosphere_handles.x = buffers.atmosphere_handle;
        }

        u32 const terrain_handle = terrain_palette_.has_value() ? resources.terrain_handle : BindlessSet::kInvalid;
        u32 const debug_handle   = main && debug_vertices_ > 0 ? resources.debug_lines_handle : BindlessSet::kInvalid;
        u32 const clamped        = atmosphere_.clamped_sampler();

        gpu::Frame const frame{
            .projection    = f32mat4{jittered},
            .screen        = f32vec4{static_cast<f32>(extent.width), static_cast<f32>(extent.height),
                                     1.0f / static_cast<f32>(extent.width),
                                     1.0f / static_cast<f32>(extent.height)},
            .cluster_depth = f32vec4{cluster_near, cluster_far, scale, bias},
            .cluster_grid  = u32vec4{kClustersX, kClustersY, kClustersZ, kMaxLightsPerCluster},
            .sun_direction = f32vec4{f32vec3{glm::normalize(sun_view)}, 0.0f},
            .sun_radiance  = f32vec4{star.colour * illuminance, 0.0f},
            .env_up        = f32vec4{f32vec3{up_view}, render_list_.ambient_share},
            .env_sky       = f32vec4{sky, 0.0f},
            .env_ground    = f32vec4{ground, 0.0f},
            .counts        = u32vec4{light_count, shadow_plan.cascade_count, kMaxObjects,
                                     shadow_plan.views[config::kPlanetShadowView].drawn ? config::kPlanetShadowView
                                                                                        : gpu::kNoShadow},
            // The cascades were fitted to the main view; any other picks by
            // which map holds each pixel.
            .shadow        = f32vec4{shadow_far, shadow_far * (1.0f - tuning.shadows.fade_fraction),
                                     tuning.shadows.normal_offset, main ? 0.0f : 1.0f},
            .exposure_range  = f32vec4{exposure.log_min, exposure.log_range, exposure.low_percentile,
                                       exposure.high_percentile},
            .exposure_adapt  = f32vec4{static_cast<f32>(frame_seconds_), exposure.speed_brighter,
                                       exposure.speed_darker, exposure.compensation},
            // Nothing stored yet on the first frame, so it jumps too.
            .exposure_limits = f32vec4{exposure.min_ev, exposure.max_ev,
                                       exposure_jump_ || !target.exposure_written ? 1.0f : 0.0f,
                                       scene.ev100},
            .atmosphere      = atmosphere_handles,
            // Pre-exposed by what tonemap will apply: last frame's metering,
            // or the pinned or scene EV before there is any.
            .taa              = f32vec4{static_cast<f32>(jitter.x), static_cast<f32>(jitter.y),
                                        target.history_valid ? 0.0f : 1.0f,
                                        exposure_from_ev100(fixed_ev100_.value_or(scene.ev100))},
            .taa_images       = u32vec4{history.x, history.y,
                                        exposure.automatic && target.exposure_written && !fixed_ev100_.has_value()
                                            ? target.exposure_sampled_handle
                                            : BindlessSet::kInvalid,
                                        clamped},
            .sky_reprojection = f32mat4{sky_reprojection},
            .post             = f32vec4{taa_ ? tuning.taa.sharpness : 0.0f, static_cast<f32>(jitter_point), 0.0f, 0.0f},
            .terrain          = u32vec4{terrain_handle, config::kSurfaceMapFace, config::kSurfaceMapBorder, 0u},
            .debug            = u32vec4{debug_handle, 0u, 0u, 0u},
            .screen_projection = f32mat4{screen != nullptr ? screen->projection : f64mat4{1.0}},
            .screen_images = u32vec4{screen != nullptr ? sensor_display_handle_ : BindlessSet::kInvalid,
                                     clamped, displays ? instrument_handle_ : BindlessSet::kInvalid, 0u},
            .screen_velocity = screen != nullptr ? screen->velocity : f32vec4{0.0f},
            .cabin           = f32vec4{tuning.cabin_ambient[0], tuning.cabin_ambient[1], tuning.cabin_ambient[2],
                                       0.0f},
            .instruments     = f32vec4{tuning.instruments.luminance,static_cast<f32>(instruments::kAtlasWidth),
                                       static_cast<f32>(instruments::kAtlasHeight), 0.0f},
            .dome_region     = instruments::uv_region(instruments::kDome),
            .planet_direction = f32vec4{f32vec3{glm::normalize(planet_view)}, static_cast<f32>(planet.sin_radius)},
            .planet_radiance  = f32vec4{planet.radiance, planet_air ? 1.0f - render_list_.ambient_share : 0.0f},
            .planet_shadow    = f32vec4{static_cast<f32>(planet_blur), static_cast<f32>(planet_reach), 0.0f, 0.0f},
            .ship_shadows     = u32vec4{config::kFirstShipView, shadow_plan.ship_count, 0u, 0u},
            .view_to_world    = f32mat4{f64mat4{glm::transpose(f64mat3{view})}},
            .stars            = f32vec4{tuning.stars.brightness, tuning.stars.density, tuning.stars.radius, 0.0f},
        };
        std::memcpy(buffers.frame.mapped(), &frame, sizeof(frame));

        // Each map's lookup goes view -> world -> light clip. The inverse view
        // carries the camera's large world position, which the light's view
        // cancels; composed in f64, only the small result is narrowed.
        f64mat4 const view_to_world = glm::inverse(view);

        u32 const   shadow_view_count = shadow_plan.view_count();
        auto* const shadow_views      = static_cast<gpu::ShadowView*>(buffers.shadow_views.mapped());
        auto* const draws             = static_cast<VkDrawIndexedIndirectCommand*>(buffers.draws.mapped());
        target.gbuffer_draws          = 0;

        for (u32 index = 0; index < shadow_view_count; ++index)
        {
            ShadowMapView const& map           = shadow_plan.views[index];
            f64mat4 const        world_to_clip = map.projection * map.light_view;

            gpu::ShadowView const gpu_view{
                .view_to_clip = f32mat4{world_to_clip * view_to_world},
                .params       = f32vec4{static_cast<f32>(map.far_distance),
                                        static_cast<f32>(map.texel), map.drawn ? map.strength : 0.0f,
                                        map.perspective ? 1.0f : 0.0f},
                .image        = u32vec4{shadows_.map_handle(index), 0u, 0u, 0u},
            };
            std::memcpy(&shadow_views[index], &gpu_view, sizeof(gpu_view));
        }

        // Composing view * model in f64 cancels the large world translations
        // against each other; only then is the result narrowed.
        auto* const objects = static_cast<gpu::Object*>(buffers.objects.mapped());
        for (u32 index = 0; index < object_count; ++index)
        {
            RenderObject const& object     = render_list_.objects[index];
            Renderable const&   renderable = object.renderable;

            // Last frame's, and this frame's kept for the next.
            f64mat4 const previous_model = target.previous_models.contains(object.entity)
                                               ? target.previous_models.get(object.entity)
                                               : object.model;
            target.current_models.emplace(object.entity, object.model);

            f64mat4 const model_view          = view * object.model;
            f64mat4 const previous_model_view = previous_view * previous_model;
            f64mat3 const normal_matrix = glm::transpose(glm::inverse(f64mat3{model_view}));

            // Untextured, with flat factors, until every map has landed; no
            // material at all draws the same way for good.
            u32vec4 textures{gpu::kNoTexture};
            f32vec4 texture_scale{0.0f};
            bool    hide_emission = false;
            u32     second_uv_occlusion = gpu::kNoTexture;
            optional<Cutout> cutout;
            if (MaterialAsset const* material = assets.material(renderable.material))
            {
                // An emissive factor meant to be masked by a map would light
                // the whole surface until the map is drawn.
                auto const live = streamer_.material_textures(*material, assets);
                if (live.has_value())
                {
                    textures            = live->maps;
                    second_uv_occlusion = live->second_uv_occlusion;
                    cutout              = material->cutout;   // as streamer_.cuts_holes says
                }
                hide_emission = static_cast<bool>(material->emission) && !live.has_value();

                // (1, 1, 1, 1) makes the shader's stretch exactly 1, which
                // leaves an atlas's UVs alone whatever the object's scale.
                texture_scale = material->tiling
                                    ? f32vec4{object.scale / material->tile.x,
                                              material->tile.x / material->tile.y}
                                    : f32vec4{1.0f};
            }

            // Terrain chunks, the objects with a Geomorph, carry a
            // TerrainVertex each: flag 1 morphs toward its target, flag 2
            // blends the terrain palette by its materials, whose UVs are then
            // metres, left for each material's own tile.
            f32vec4 morph{0.0f};
            u32vec4 morph_masks{0u};
            f32vec4 period_offset{0.0f};
            if (object.geomorph.has_value())
            {
                Geomorph const& geomorph = *object.geomorph;
                u32 const       flags    = (geomorph_ ? 1u : 0u) | (terrain_palette_.has_value() ? 2u : 0u);
                morph       = f32vec4{geomorph.start, 1.0f / std::max(geomorph.end - geomorph.start, 1e-3f),
                                      geomorph.extent, geomorph.voxel};
                morph_masks = u32vec4{geomorph.coarser, geomorph.finer, flags, streamer_.terrain_vertices()};
                period_offset = f32vec4{geomorph.period_offset, static_cast<f32>(geomorph.face)};
                if (terrain_palette_.has_value())
                {
                    texture_scale = f32vec4{1.0f};
                }
            }
            else if (second_uv_occlusion != gpu::kNoTexture)
            {
                // Its mesh's part of the same stream holds the second UVs.
                morph_masks = u32vec4{second_uv_occlusion, 0u, 64u, streamer_.terrain_vertices()};
            }
            if (cutout.has_value())
            {
                morph_masks.z  |= cutout->double_sided ? 128u | 256u : 128u;
                period_offset.x = cutout->cutoff;
            }

            // Shaded from its body's surface map once the map's textures have
            // landed: a coarse chunk with flag 4, which leaves its palette
            // alone until then, and an impostor, which draws nothing until
            // then.
            f32vec4 surface_map{0.0f};
            bool    impostor = false;
            if (object.body_map.has_value())
            {
                BodyMap const&             body_map = *object.body_map;
                MaterialAsset const* const map      = assets.material(body_map.material);
                auto const                 live =
                    map != nullptr ? streamer_.material_textures(*map, assets) : nullopt;
                impostor = body_map.impostor;
                if (live.has_value())
                {
                    textures    = live->maps;
                    surface_map = impostor ? f32vec4{body_map.height, 0.0f, body_map.radius}
                                           : f32vec4{body_map.corner, body_map.radius};
                    if (!impostor)
                    {
                        morph_masks.z |= 4u;
                    }
                }
                else if (impostor)
                {
                    continue;
                }
            }

            // Every view screen shows the sensor when it was drawn, with flag
            // 8 and its own angles. Its UVs are angles, so they stay as they
            // are.
            f32vec4 view_screen{0.0f};
            if (screen != nullptr && object.screen.has_value())
            {
                ViewScreen const& angles = *object.screen;
                morph_masks.z |= 8u;
                texture_scale = f32vec4{1.0f};
                view_screen   = f32vec4{static_cast<f32>(angles.azimuth), static_cast<f32>(angles.elevation_high),
                                        static_cast<f32>(angles.elevation_high - angles.elevation_low),
                                        tuning.sensor.luminance};
            }
            if (displays && object.display.has_value())
            {
                morph_masks.z |= 32u;
                texture_scale = f32vec4{1.0f};
                view_screen   = object.display->region;
            }
            if (object.indoors)
            {
                morph_masks.z |= 16u;
            }

            // Only through its emission map, so not before that has landed.
            f32vec3 emissive = hide_emission ? f32vec3{0.0f} : renderable.emissive;
            if (object.glow.has_value() && textures.w != gpu::kNoTexture)
            {
                Glow const& glow = *object.glow;
                morph_masks.z |= 512u;
                morph       = glow.across_x;
                surface_map = glow.across_z;
                view_screen = glow.kelvin;
                emissive    = f32vec3{glow.luminance};
            }

            gpu::Object const gpu_object{
                .mvp               = f32mat4{jittered * model_view},
                .prev_mvp          = f32mat4{previous_projection * previous_model_view},
                .model_view        = f32mat4{model_view},
                .normal_view       = f32mat4{f64mat4{normal_matrix}},
                .albedo_roughness  = f32vec4{renderable.albedo, renderable.roughness},
                .emissive_metallic = f32vec4{emissive, renderable.metallic},
                .textures          = textures,
                .texture_scale     = texture_scale,
                .morph             = morph,
                .morph_masks       = morph_masks,
                .period_offset     = period_offset,
                .surface_map       = surface_map,
                .screen            = view_screen,
            };
            std::memcpy(&objects[index], &gpu_object, sizeof(gpu_object));

            // A mesh still waiting for its upload is left out, not drawn
            // from memory that holds nothing yet; so is one out of view.
            GeometryPool::Range const* range = streamer_.mesh_range(renderable.mesh);
            // A morph target lies in the parent's cell, which can reach a
            // parent voxel past the chunk's own box.
            f64vec3 const centre{view * f64vec4{object.bounds_centre, 1.0}};
            f64 const     radius = object.bounds_radius +
                               (object.geomorph.has_value() ? 2.0 * static_cast<f64>(object.geomorph->voxel) : 0.0);
            if (range != nullptr && range->resident &&
                sphere_in_view(centre, radius, projection[0][0], projection[1][1]))
            {
                if (impostor)
                {
                    impostor_order_.push_back(draw_command(*range, index));
                    continue;
                }
                f64 const nearest = std::max(glm::length(centre) - radius, 0.0);
                (cutout.has_value() ? cutout_order_ : gbuffer_order_).emplace_back(nearest, draw_command(*range, index));
            }
        }

        // Ties, every chunk the camera stands in, keep object order.
        std::ranges::stable_sort(gbuffer_order_, {}, [](auto const& entry) { return entry.first; });
        for (auto const& [distance, command] : gbuffer_order_)
        {
            draws[target.gbuffer_draws++] = command;
        }
        gbuffer_order_.clear();

        // Every object is one draw at most, so these still fit.
        std::ranges::stable_sort(cutout_order_, {}, [](auto const& entry) { return entry.first; });
        target.cutout_draws = 0;
        for (auto const& [distance, command] : cutout_order_)
        {
            draws[target.gbuffer_draws + target.cutout_draws++] = command;
        }
        cutout_order_.clear();

        target.impostor_draws = static_cast<u32>(impostor_order_.size());
        std::ranges::copy(impostor_order_, draws + target.gbuffer_draws + target.cutout_draws);
        impostor_order_.clear();

        // Only this frame's objects carry over, so a destroyed entity's entry
        // goes with it, and a recycled entity id never meets a stale one.
        std::swap(target.previous_models, target.current_models);
        target.current_models.clear();

        auto* const lights = static_cast<gpu::Light*>(buffers.lights.mapped());
        for (u32 index = 0; index < light_count; ++index)
        {
            RenderLight const& source = render_list_.lights[index];
            Light const&       light  = source.light;
            f64vec4 const      view_position  = view * f64vec4{source.position, 1.0};
            f64vec3 const      view_direction = f64vec3{view * f64vec4{source.direction, 0.0}};

            u32 shadow = gpu::kNoShadow;
            for (u32 slot = 0; slot < shadow_plan.spot_count; ++slot)
            {
                if (shadow_plan.spot_lights[slot] == index)
                {
                    shadow = config::kFirstSpotView + slot;
                }
            }

            gpu::Light const gpu_light{
                .position_radius     = f32vec4{f32vec3{view_position}, light.radius},
                .colour_intensity    = f32vec4{light.colour, light.intensity},
                .direction_cos_outer = f32vec4{f32vec3{glm::normalize(view_direction)},
                                               light.cos_outer},
                .cos_inner           = light.cos_inner,
                .shadow              = shadow,
                .reach               = static_cast<u32>(light.reach),
                .pad0                = 0,
            };
            std::memcpy(&lights[index], &gpu_light, sizeof(gpu_light));
        }

        auto* const plumes = static_cast<gpu::Plume*>(buffers.plumes.mapped());
        for (size_t index = 0; index < render_list_.plumes.size(); ++index)
        {
            RenderPlume const& source = render_list_.plumes[index];
            Plume const&       plume  = source.plume;

            // Short rather than faint at little thrust.
            f32 const        full = std::min(plume.strength, 2.0f);
            gpu::Plume const gpu_plume{
                .position_radius = f32vec4{f32vec3{f64vec3{view * f64vec4{source.position, 1.0}}}, plume.radius},
                .along_length    = f32vec4{f32vec3{glm::normalize(f64vec3{view * f64vec4{source.direction, 0.0}})},
                                           plume.length * (0.3f + 0.7f * full)},
                .radiance        = f32vec4{source.colour * (plume.luminance * (0.4f + 0.6f * full)), plume.phase},
                .puffs           = f32vec4{plume.pulses > 0.0f ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f},
            };
            std::memcpy(&plumes[index], &gpu_plume, sizeof(gpu_plume));
        }
    }
}
