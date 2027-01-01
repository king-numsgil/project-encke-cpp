#include "core/pch.hpp"

#include "app.hpp"

#include "core/log.hpp"
#include "ui/image_window.hpp"

#include <imgui.h>

// The overlay's windows, and the lines debug drawing shows.
namespace encke
{
    namespace
    {
        // The motion gain slider's range. Motion is per-frame displacement:
        // the top end suits an uncapped couple of thousand frames a second,
        // the bottom a frame-limited 60.
        constexpr f32 kMotionGainMin = 10.0f;
        constexpr f32 kMotionGainMax = 100000.0f;

        // Where each debug window first opens: beside the stats window and
        // clear of one another at the default 1280x720, so opening them all
        // does not stack them.
        f32vec2 debug_window_position(u32 index)
        {
            constexpr f32 kLeft   = 470.0f;
            constexpr f32 kTop    = 10.0f;
            constexpr f32 kStepX  = 410.0f;
            constexpr f32 kStepY  = 270.0f;

            return f32vec2{kLeft + kStepX * static_cast<f32>(index % 2u),
                           kTop + kStepY * static_cast<f32>(index / 2u)};
        }

        // Collision shapes by what they belong to: ground chunks, the
        // scene's props, bodies waiting for their ground, awake bodies,
        // sleeping ones.
        u32 collision_colour(physics::PhysicsWorld::ShapeKind kind)
        {
            using Kind = physics::PhysicsWorld::ShapeKind;
            switch (kind)
            {
            case Kind::Ground: return rgb(f32vec3{1.0f, 0.55f, 0.1f});
            case Kind::Static: return rgb(f32vec3{0.9f, 0.9f, 0.9f});
            case Kind::Held:   return rgb(f32vec3{1.0f, 0.15f, 0.15f});
            case Kind::Awake:  return rgb(f32vec3{0.3f, 1.0f, 0.3f});
            case Kind::Asleep: return rgb(f32vec3{0.3f, 0.6f, 1.0f});
            }
            return rgb(f32vec3{1.0f});
        }
    }

    void App::draw_ui()
    {
        ui_.begin_frame();

        if (show_ui_)
        {
            AssetWorker const&               asset_worker = assets_.worker();
            array<StatsWindow::Threads, 2> const threads{{
                {.name = "terrain", .loads = pool_.loads(), .queued = pool_.outstanding()},
                {.name   = "assets",
                 .loads  = span<ThreadLoad const>{&asset_worker.load(), 1},
                 .queued = asset_worker.outstanding()},
            }};

            if (show_stats_)
            {
                stats_.draw(StatsWindow::Info{
                    .device       = device_.properties().deviceName,
                    .present_mode = swapchain_.present_mode_name(),
                    .extent       = swapchain_.extent(),
                    .limit_frames = &limit_frames_,
                    .limit_hz     = FrameLimiter::kHz,
                    .taa          = &taa_,
                    .threads      = threads,
                });
                renderer_.set_taa(taa_);
            }

            ImGui::SetNextWindowPos(ImVec2{10.0f, 460.0f}, ImGuiCond_FirstUseEver);
            if (ImGui::Begin("Debug draw", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            {
                auto wireframe = static_cast<int>(renderer_.wireframe());
                ImGui::TextUnformatted("Wireframe (F4)");
                ImGui::RadioButton("off", &wireframe, static_cast<int>(Wireframe::Off));
                ImGui::SameLine();
                ImGui::RadioButton("overlay", &wireframe, static_cast<int>(Wireframe::Overlay));
                ImGui::SameLine();
                ImGui::RadioButton("only", &wireframe, static_cast<int>(Wireframe::Only));
                renderer_.set_wireframe(static_cast<Wireframe>(wireframe));

                ImGui::Checkbox("Collision shapes (F5)", &show_collision_);
                ImGui::Checkbox("Octree chunks (F6)", &show_octree_);
                ImGui::Text("%zu lines", debug_lines_.lines().size());
            }
            ImGui::End();

            for (u32 index = 0; index < kDebugWindowCount; ++index)
            {
                auto const window = static_cast<DebugWindow>(index);

                function<void()> controls;
                if (window == DebugWindow::Motion)
                {
                    controls = [this] {
                        ImGui::SliderFloat("gain", &motion_gain_, kMotionGainMin, kMotionGainMax,
                                           "%.0f", ImGuiSliderFlags_Logarithmic);
                    };
                }

                image_window(debug_window_title(window), debug_windows_[index],
                             renderer_.debug_window_image(window), swapchain_.extent(),
                             debug_window_position(index), controls);
            }

            joysticks_.refresh();
            input_window_.draw(show_input_window_, joysticks_, input_log_directory_, input_, bindings_);
        }

        // Whether or not the overlay is shown.
        if (saves_games_)
        {
            menu_request_ = menu_.draw(universe_.has_value() ? optional{UniverseMenu::Playing{
                                                                    .folder = universe_->folder, .name = universe_->name}}
                                                             : nullopt);
        }

        ui_.end_frame();

        // An edit runs from the next frame. One that does not apply leaves
        // the map running as it was; the log says why.
        if (bindings_.revision() != applied_revision_ && !apply_bindings())
        {
            log::error("input: the edited bindings were not applied");
        }

        // After the UI, which may have closed a window this frame: the
        // renderer must draw exactly the images the draw data samples.
        for (u32 index = 0; index < kDebugWindowCount; ++index)
        {
            renderer_.set_debug_window_open(static_cast<DebugWindow>(index),
                                            show_ui_ && debug_windows_[index]);
        }
        renderer_.set_motion_gain(motion_gain_);
    }

    void App::collect_debug_lines()
    {
        debug_lines_.clear();

        if (show_collision_)
        {
            physics_.collision_triangles(
                scene_.registry, [this](physics::PhysicsWorld::ShapeKind kind, span<f64vec3 const> triangles) {
                    u32 const colour = collision_colour(kind);
                    for (size_t index = 0; index + 2 < triangles.size(); index += 3)
                    {
                        debug_lines_.triangle(triangles[index], triangles[index + 1], triangles[index + 2], colour);
                    }
                });
        }

        // Each chunk's box in its body's frame, coloured by LOD like the
        // wireframe. Shrunk a little, so neighbours' edges stay apart.
        if (show_octree_)
        {
            terrain_.each_drawn([this](entt::entity body, terrain::BodyTerrain const& terrain,
                                       terrain::NodeKey const& key) {
                WorldTransform const* const world = scene_.registry.try_get<WorldTransform>(body);
                if (world == nullptr)
                {
                    return;
                }
                f64 const     edge   = terrain.voxel_size(key.lod) * static_cast<f64>(terrain::ChunkRequest{}.cells);
                f64vec3 const centre = f64vec3{key.origin} * terrain.base_voxel_size + edge * 0.5;
                debug_lines_.box(world->position + world->rotation * centre, world->rotation,
                                 f64vec3{edge * 0.5 * 0.99}, lod_colour(terrain.voxel_size(key.lod)));
            });
        }

        renderer_.set_debug_lines(&debug_lines_);
    }
}
