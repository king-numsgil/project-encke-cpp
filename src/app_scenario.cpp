#include "core/pch.hpp"

#include "app.hpp"

#include "config/render.hpp"
#include "core/log.hpp"
#include "mods/mod_host.hpp"
#include "physics/components.hpp"
#include "physics/ship_flight.hpp"
#include "render/pixels.hpp"

#include <cmath>

// What a scenario's settings and steps do to the app. Which step is at hand,
// and what failed, is scenario::Runner's.
namespace encke
{
    using scenario::StepResult;

    namespace
    {
        f64vec3 to_vec(array<f64, 3> const& a)
        {
            return f64vec3{a[0], a[1], a[2]};
        }
    }

    void App::apply_settings(scenario::Settings const& settings)
    {
        if (settings.ui.has_value())
        {
            show_ui_ = *settings.ui;
        }
        if (settings.stats.has_value())
        {
            show_stats_ = *settings.stats;
        }
        if (settings.taa.has_value())
        {
            taa_ = *settings.taa;
            renderer_.set_taa(taa_);
            log::info("TAA %s", taa_ ? "on" : "off");
        }
        if (settings.lamps.has_value())
        {
            scene_.lamps = *settings.lamps;
            log::info("lamps %s", *settings.lamps ? "on" : "off");
        }
        if (settings.geomorph.has_value())
        {
            renderer_.set_geomorph(*settings.geomorph);
            log::info("geomorph %s", *settings.geomorph ? "on" : "off");
        }
        if (settings.frame_limit.has_value())
        {
            limit_frames_ = *settings.frame_limit;
        }
        if (settings.tonemap.has_value())
        {
            renderer_.set_tonemap(*settings.tonemap);
            log::info("tonemap: %s", tonemap_name(*settings.tonemap));
        }
        if (settings.ev100.has_value())
        {
            renderer_.set_fixed_ev100(settings.ev100);
            log::info("exposure pinned to EV100 %.2f", static_cast<f64>(*settings.ev100));
        }
        if (settings.shading.has_value())
        {
            renderer_.set_debug_view(*settings.shading);
            log::info("debug view: %s", debug_view_name(*settings.shading));
        }
        if (settings.windows.has_value())
        {
            debug_windows_.fill(false);
            for (DebugWindow const window : *settings.windows)
            {
                debug_windows_[static_cast<u32>(window)] = true;
            }
        }
        if (settings.time.has_value())
        {
            fixed_time_ = settings.time;
            log::info("animation pinned to t=%.3f s", *fixed_time_);
        }
        if (settings.wireframe.has_value())
        {
            renderer_.set_wireframe(*settings.wireframe);
            log::info("wireframe: %s", wireframe_name(*settings.wireframe));
        }
        if (settings.collision.has_value())
        {
            show_collision_ = *settings.collision;
        }
        if (settings.octree.has_value())
        {
            show_octree_ = *settings.octree;
        }
        if (settings.orbits.has_value())
        {
            run_orbits_ = *settings.orbits;
        }
        if (settings.helm.has_value())
        {
            keep_helm_ = *settings.helm;
        }
        if (settings.movement.has_value() && *settings.movement != movement_)
        {
            set_movement(*settings.movement);
        }
    }

    void App::remember_settings()
    {
        scenario_defaults_ = scenario::Settings{
            .ui            = false,
            .stats         = true,
            .taa           = taa_,
            .geomorph      = renderer_.geomorph(),
            .lamps         = scene_.lamps,
            .frame_limit   = limit_frames_,
            .tonemap       = renderer_.tonemap(),
            .ev100         = nullopt,
            .shading       = renderer_.debug_view(),
            .windows       = vector<DebugWindow>{},
            .time          = 0.0,
            .wireframe     = renderer_.wireframe(),
            .collision     = false,
            .octree        = false,
            .movement      = Movement::Jetpack,
            .orbits        = false,
            .helm          = false,
            .scene         = nullopt,
            .game          = nullopt,
            .mods          = nullopt,
            .srgb_ui       = nullopt,
            .collision_lod = nullopt,
        };
    }

    void App::start_scenario(size_t index)
    {
        runner_.start(index);

        fixed_time_ = 0.0;
        show_ui_    = false;
        scenario::Settings const& settings = runner_.current().settings;
        apply_settings(settings);
        if (settings.movement.value_or(movement_) != movement_)
        {
            runner_.fail();
        }
    }

    void App::reset_for_next_scenario()
    {
        new_game(runner_.at(runner_.index() + 1).settings.game);
        terrain_.set_frozen(false);
        frozen_pose_.reset();

        // This frame has them already, injected before the last step ran. Left
        // so, a held thrust pushes the ship just put back, which then never
        // sleeps, and the next scenario's settle waits for good.
        for (auto const& [action, value] : held_actions_)
        {
            input_.inject(action, f32vec3{0.0f});
        }
        held_actions_.clear();
        renderer_.set_fixed_ev100(nullopt);
        apply_settings(scenario_defaults_);
    }

    bool App::finish_scenario()
    {
        if (!runner_.finish())
        {
            return false;
        }
        reset_for_next_scenario();
        start_scenario(runner_.index() + 1);
        return true;
    }

    void App::spawn(scenario::Spawn const& spawn)
    {
        f64vec3 const count{static_cast<f64>(spawn.count[0]), static_cast<f64>(spawn.count[1]),
                            static_cast<f64>(spawn.count[2])};
        f64vec3 const spacing = to_vec(spawn.spacing);
        f64vec3 const first   = to_vec(spawn.position) - (count - 1.0) * spacing * 0.5;
        f64vec3 const size    = spawn.shape == scenario::Shape::Sphere ? f64vec3{spawn.size[0]}
                                                                        : to_vec(spawn.size);
        f64 const     tilt    = spawn.tilt * 3.14159265358979323846 / 180.0;

        u32 index = 0;
        for (u32 z = 0; z < spawn.count[2]; ++z)
        {
            for (u32 y = 0; y < spawn.count[1]; ++y)
            {
                for (u32 x = 0; x < spawn.count[0]; ++x, ++index)
                {
                    // An axis that turns with the index, the same every run.
                    f64 const     turn = static_cast<f64>(index);
                    f64vec3 const axis = glm::normalize(f64vec3{std::sin(turn * 1.3), 1.0, std::cos(turn * 0.7)});

                    entt::entity const entity = scene_.registry.create();
                    game_.spawned.push_back(entity);
                    scene_.registry.emplace<Transform>(
                        entity, Transform{
                                    .position = scene_.to_world(first + f64vec3{x, y, z} * spacing),
                                    .rotation = scene_.rotation() * glm::angleAxis(tilt, axis),
                                    .scale    = f32vec3{size},
                                    .parent   = scene_.frame(),
                                });
                    scene_.registry.emplace<Renderable>(
                        entity, Renderable{
                                    .mesh     = spawn.shape == scenario::Shape::Sphere ? scene_.sphere_mesh
                                                                                       : scene_.cube_mesh,
                                    .material  = scene_.crate_material,
                                    .roughness = 1.0f,
                                    .metallic  = 1.0f,   // the map's, which is none
                                });
                    if (spawn.shape == scenario::Shape::Sphere)
                    {
                        physics_.add_sphere(scene_.registry, entity);
                    }
                    else
                    {
                        physics_.add_box(scene_.registry, entity);
                    }
                }
            }
        }
        log::info("physics: %u bodies spawned, %u in all", index, physics_.bodies());
    }

    bool App::keep_or_restore(bool save)
    {
        if (scene_kind_ != SceneKind::Space)
        {
            log::error("scenario: only the space scene can be saved");
            return false;
        }
        // Beside the captures, never among the user's.
        static constexpr char kFolder[] = "scenario";
        mods_->set_saves(runner_.output() / "saves");
        if (save)
        {
            return game_.save(kFolder, runner_.current().name) == mods::SaveResult::Saved;
        }

        Movement const movement = movement_;
        if (!mods_->read_save(kFolder, 0) || !new_game(nullopt))
        {
            return false;
        }
        return movement == movement_ || set_movement(movement);
    }

    StepResult App::run_step(scenario::Step const& step)
    {
        u32 const frames = runner_.step_frames();
        return std::visit(
            [this, frames](auto const& s) -> StepResult {
                using S = std::decay_t<decltype(s)>;

                if constexpr (std::is_same_v<S, scenario::Settle>)
                {
                    // Frozen, the octree is not trying to reach what the
                    // camera wants, so it never goes idle; the assets still
                    // must.
                    // The space scene has no terrain to settle.
                    bool const ground = scene_kind_ == SceneKind::Space || terrain_.frozen() || terrain_.idle();
                    bool const idle   = ground && assets_.idle() && !scene_.spawning() &&
                                      renderer_.streaming_idle() && physics_.idle();
                    // How many frames that took differs from run to run, so
                    // the ships' systems would be anywhere between two ticks.
                    bool const on_tick = physics_.steps() % Game::kSystemTickSteps == 0;
                    if (frames >= s.min_frames && idle && on_tick)
                    {
                        return StepResult::Done;
                    }
                    if (frames >= s.timeout_frames)
                    {
                        log::error("scenario: not settled after %u frames", s.timeout_frames);
                        return StepResult::Failed;
                    }
                    return StepResult::Running;
                }
                else if constexpr (std::is_same_v<S, scenario::Capture>)
                {
                    // TAA's history holds every frame before, however many
                    // there were: discard it and wait one jitter cycle, so the
                    // capture is the same image on every run. The frame is
                    // taken by tick_scenario, once this says so.
                    if (frames == 0)
                    {
                        renderer_.reset_taa();
                    }
                    return StepResult::Running;
                }
                else if constexpr (std::is_same_v<S, scenario::Camera>)
                {
                    if (movement_ == Movement::Seat)
                    {
                        log::error("scenario: the seat holds the camera; set \"movement\": \"jetpack\" first");
                        return StepResult::Failed;
                    }
                    place_camera(to_vec(s.position), to_vec(s.target), to_vec(s.up));
                    return StepResult::Done;
                }
                else if constexpr (std::is_same_v<S, scenario::Fly>)
                {
                    if (frames >= s.frames)
                    {
                        return StepResult::Done;
                    }
                    Transform& camera = scene_.registry.get<Transform>(scene_.camera);
                    camera.position += camera_frame().rotation * to_vec(s.velocity) / kScenarioStepHz;
                    return StepResult::Running;
                }
                else if constexpr (std::is_same_v<S, scenario::Wait>)
                {
                    return frames >= s.frames ? StepResult::Done : StepResult::Running;
                }
                else if constexpr (std::is_same_v<S, scenario::FreezeTerrain>)
                {
                    terrain_.set_frozen(true);
                    return StepResult::Done;
                }
                else if constexpr (std::is_same_v<S, scenario::ThawTerrain>)
                {
                    terrain_.set_frozen(false);
                    return StepResult::Done;
                }
                else if constexpr (std::is_same_v<S, scenario::Interactive>)
                {
                    return StepResult::Done;
                }
                else if constexpr (std::is_same_v<S, scenario::Spawn>)
                {
                    spawn(s);
                    return StepResult::Done;
                }
                else if constexpr (std::is_same_v<S, scenario::PlaceModel>)
                {
                    // Checked here: a model that fails to load only leaves
                    // its place empty.
                    string const    file = asset_path(s.file);
                    std::error_code error;
                    if (!std::filesystem::exists(file, error))
                    {
                        log::error("scenario: no model %s", file.c_str());
                        return StepResult::Failed;
                    }
                    scene_.add_model(assets_, file, to_vec(s.position), s.indoors);
                    return StepResult::Done;
                }
                else if constexpr (std::is_same_v<S, scenario::PlaceLight>)
                {
                    scene_.add_spot(to_vec(s.position), to_vec(s.target),
                                    f32vec3{s.colour[0], s.colour[1], s.colour[2]}, s.intensity, s.angle, s.radius);
                    return StepResult::Done;
                }
                else if constexpr (std::is_same_v<S, scenario::ShowPage>)
                {
                    if (!mods_->show_page(s.display, s.page))
                    {
                        log::error("scenario: no display \"%s\" on the ship, or no page \"%s\"", s.display.c_str(),
                                   s.page.c_str());
                        return StepResult::Failed;
                    }
                    return StepResult::Done;
                }
                else if constexpr (std::is_same_v<S, scenario::TurnKnob>)
                {
                    if (!mods_->turn_knob(s.knob, s.to))
                    {
                        log::error("scenario: no knob \"%s\" on the ship, or no position \"%s\" of it", s.knob.c_str(),
                                   s.to.c_str());
                        return StepResult::Failed;
                    }
                    return StepResult::Done;
                }
                else if constexpr (std::is_same_v<S, scenario::SaveGame> || std::is_same_v<S, scenario::LoadGame>)
                {
                    return keep_or_restore(std::is_same_v<S, scenario::SaveGame>) ? StepResult::Done
                                                                                  : StepResult::Failed;
                }
                else if constexpr (std::is_same_v<S, scenario::Look>)
                {
                    if (movement_ != Movement::Seat)
                    {
                        log::error("scenario: look needs \"movement\": \"seat\"");
                        return StepResult::Failed;
                    }
                    seat_.face(glm::radians(s.left), glm::radians(s.up));
                    return StepResult::Done;
                }
                else if constexpr (std::is_same_v<S, scenario::Walk>)
                {
                    if (movement_ != Movement::Walk)
                    {
                        log::error("scenario: walk needs \"movement\": \"walk\"");
                        return StepResult::Failed;
                    }
                    // Counted in steps, not frames: a frame waiting on new
                    // ground takes none, and counting it would walk a
                    // different distance whenever the pool ran slower.
                    if (frames == 0)
                    {
                        walk_until_ = physics_.steps() + s.frames;
                    }
                    if (physics_.steps() >= walk_until_)
                    {
                        return StepResult::Done;
                    }
                    input_.inject(actions_.walk_move,
                                  f32vec3{static_cast<f32>(s.move[0]), static_cast<f32>(s.move[1]), 0.0f});
                    input_.inject(actions_.sprint, f32vec3{s.sprint ? 1.0f : 0.0f, 0.0f, 0.0f});
                    input_.inject(actions_.jump, f32vec3{s.jump ? 1.0f : 0.0f, 0.0f, 0.0f});
                    return StepResult::Running;
                }
                else if constexpr (std::is_same_v<S, scenario::Action>)
                {
                    optional<input::ActionId> const action = input_.map().find_action(s.action);
                    if (!action.has_value())
                    {
                        log::error("scenario: no action \"%s\"", s.action.c_str());
                        return StepResult::Failed;
                    }
                    f32vec3 value{0.0f};
                    for (size_t axis = 0; axis < s.value.size(); ++axis)
                    {
                        value[axis] = s.value[axis];
                    }
                    std::erase_if(held_actions_, [&](auto const& held) { return held.first == *action; });
                    if (s.hold)
                    {
                        held_actions_.emplace_back(*action, value);
                    }
                    if (frames >= s.frames)
                    {
                        return StepResult::Done;
                    }
                    input_.inject(*action, value);
                    return StepResult::Running;
                }
                else
                {
                    static_assert(std::is_same_v<S, scenario::Settings>);
                    apply_settings(s);
                    return s.movement.value_or(movement_) == movement_ ? StepResult::Done : StepResult::Failed;
                }
            },
            step);
    }

    bool App::tick_scenario()
    {
        using Tick = scenario::Runner::Tick;
        switch (runner_.tick([this](scenario::Step const& step) { return run_step(step); }))
        {
        case Tick::Waiting:
        {
            // A capture's frame comes once TAA has had its jitter cycle.
            u32 const settle = renderer_.taa() ? config::render().taa.jitter_count : 0u;
            return std::holds_alternative<scenario::Capture>(runner_.step()) && runner_.step_frames() >= settle;
        }
        case Tick::HandedOver:
            ui_.set_input_blocked(looking_);
            return false;
        case Tick::Finished:
            return false;
        }
        return false;
    }

    bool App::passes_unseen() const
    {
        // With the limiter on, somebody may be watching. On the ground, what
        // the octree shows depends on the frames that were drawn before.
        if (!runner_.running() || limit_frames_ || scene_kind_ != SceneKind::Space || runner_.out_of_steps())
        {
            return false;
        }
        scenario::Step const& step = runner_.step();
        return std::holds_alternative<scenario::Wait>(step) || std::holds_alternative<scenario::Action>(step);
    }

    void App::finish_capture()
    {
        scenario::Capture const&    capture = std::get<scenario::Capture>(runner_.step());
        std::filesystem::path const path    = runner_.output() / capture.file;

        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);
        if (error || !save_capture(path))
        {
            log::error("scenario: could not write %s", path.string().c_str());
            runner_.fail();
            return;
        }
        runner_.end_step();
    }

    bool App::save_capture(std::filesystem::path const& path)
    {
        // The copy is in the frame just submitted.
        device_.wait_idle();

        optional<Renderer::Capture> capture = renderer_.take_capture();
        if (!capture.has_value())
        {
            log::error("no capture: the swapchain cannot be copied from");
            return false;
        }

        bool const bgra = capture->format == VK_FORMAT_B8G8R8A8_SRGB ||
                          capture->format == VK_FORMAT_B8G8R8A8_UNORM;
        bool const rgba = capture->format == VK_FORMAT_R8G8B8A8_SRGB ||
                          capture->format == VK_FORMAT_R8G8B8A8_UNORM;
        if (!bgra && !rgba)
        {
            log::error("no capture: swapchain format %d is not 8-bit RGBA or BGRA",
                       static_cast<int>(capture->format));
            return false;
        }

        Pixels pixels{.width = capture->width, .height = capture->height,
                      .rgba = std::move(capture->pixels)};
        for (size_t at = 0; at < pixels.rgba.size(); at += 4)
        {
            if (bgra)
            {
                std::swap(pixels.rgba[at], pixels.rgba[at + 2]);
            }
            pixels.rgba[at + 3] = 255;   // the swapchain's alpha means nothing
        }

        string const file = path.string();
        if (!save_png(file, pixels))
        {
            return false;
        }
        // The ship's velocity in full, since two runs that part ways part
        // there first.
        f64vec3 velocity{0.0};
        if (auto const* const flight = scene_.registry.try_get<physics::ShipFlight>(scene_.ship))
        {
            velocity = flight->velocity;
        }
        log::info("captured %ux%u to %s; physics step %llu, ship at %.17g %.17g %.17g m/s", pixels.width,
                  pixels.height, file.c_str(), static_cast<unsigned long long>(physics_.steps()), velocity.x,
                  velocity.y, velocity.z);
        // Where a walk ended, which a picture says only roughly.
        log::info("captured from %s", scenario::to_json(camera_step()).c_str());
        return true;
    }
}
