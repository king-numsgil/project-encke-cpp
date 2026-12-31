#include "core/pch.hpp"

#include "app.hpp"

#include "config/physics.hpp"
#include "config/render_sizes.hpp"
#include "config/terrain.hpp"
#include "config/terrain_sizes.hpp"
#include "core/log.hpp"
#include "core/memory.hpp"
#include "input/sdl_input.hpp"
#include "mods/mod_host.hpp"
#include "platform/cpu.hpp"
#include "platform/paths.hpp"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include <imgui.h>

namespace encke
{
    namespace
    {
        constexpr char kTitle[] = "encke";
        constexpr i32  kWidth   = 1280;
        constexpr i32  kHeight  = 720;

        // Longest frame the camera and exposure will integrate over at once.
        constexpr f64 kMaxFrameSeconds = 0.1;
    }

    App::~App()
    {
        // Members are destroyed after this body runs, so this is the last
        // chance to be sure no command buffer is still executing.
        device_.wait_idle();
    }

    terrain::OctreeSettings App::octree_settings()
    {
        config::Terrain const& tuning = config::terrain();
        return terrain::OctreeSettings{
            .finest_lod   = tuning.finest_lod,
            .split_factor = tuning.split_factor,
            .cull_factor  = tuning.cull_factor,
            .map_layout   = terrain::SurfaceMapLayout{.face = config::kSurfaceMapFace, .border = config::kSurfaceMapBorder},
            .map_lod      = tuning.surface_map_lod,
            .impostor_hysteresis = tuning.impostor_hysteresis,
            .map_cache           = cache_directory(),
        };
    }

    bool App::init(AppOptions const& options, mods::ModHost& mods)
    {
        mods_ = &mods;
        log::info("allocator: %s", memory::backend_name());

        // First, so a mistake in a file stops the run before a window opens.
        if (!runner_.load(options.scenarios, options.output))
        {
            return false;
        }
        bool const srgb_ui = !runner_.empty() && runner_.startup().srgb_ui.value_or(false);

        CpuInfo const cpu = query_cpu();
        log::info("cpu: %u physical cores, %u logical processors", cpu.physical_cores,
                  cpu.logical_processors);

        // Must precede SDL_Init, which window_.init performs, and every
        // other SDL call: SDL caches some of what it allocates, such as the
        // base path, and frees it at SDL_Quit with whatever allocator is
        // installed then.
        if (!memory::install_sdl_allocator())
        {
            return false;
        }

        // Before the window too: a binding file with a mistake stops the run.
        if (!load_input())
        {
            return false;
        }

        if (!window_.init(kTitle, kWidth, kHeight))
        {
            return false;
        }

        if (!vulkan_.init(window_) || !device_.init(vulkan_, srgb_ui))
        {
            return false;
        }

        if (!allocator_.init(vulkan_, device_))
        {
            return false;
        }

        if (!swapchain_.init(vulkan_, device_, window_.pixel_size()))
        {
            return false;
        }

        if (!renderer_.init(allocator_, device_, swapchain_))
        {
            return false;
        }

        if (!ui_.init(window_, allocator_, device_, renderer_.bindless(), swapchain_,
                      config::kFramesInFlight))
        {
            return false;
        }
        if (!instruments_.init(allocator_, device_, renderer_.bindless(), config::kFramesInFlight))
        {
            return false;
        }
        // Windows where they first open, not where the user left them: no
        // imgui.ini under a scenario, read or written. ImGui reads it on the
        // first frame, which has not been.
        // Nor does the UI see the mouse or keys, or the cursor resting over a
        // button would light it in a capture.
        if (!runner_.empty())
        {
            ImGui::GetIO().IniFilename = nullptr;
            ui_.set_input_blocked(true);
        }

        // The input system first, so a joystick that has gone is let go of
        // by its identity before the device list forgets it. Typing into the
        // UI presses nothing.
        window_.set_event_hook([this](SDL_Event const& event) {
            ui_.process_event(event);
            input::translate(event, joysticks_, !ui_.wants_text(), input_);
            joysticks_.handle(event);
        });

        // Input logs land where imgui.ini does.
        input_log_directory_ = settings_directory();

        assets_.start();
        scene_kind_ = runner_.empty() ? options.scene : runner_.startup().scene.value_or(SceneKind::Field);
        if (scene_kind_ == SceneKind::Space)
        {
            scene_.build_space(assets_);
        }
        else
        {
            scene_.build_test_planet(assets_, config::terrain().finest_lod);
        }

        // One core left for this thread and the driver's.
        u32 const workers = std::max(cpu.physical_cores, 2u) - 1;
        pool_.start(workers, "terrain");
        log::info("worker pool: %u threads", pool_.size());

        // Physics takes the logical processors the physical cores leave: the
        // hyperthreads beside the terrain workers and this thread. Jolt's
        // step is mostly pointer chasing and branches, which shares a core
        // with the terrain's SIMD better than more SIMD would.
        u32 const usual_lod     = config::physics().collision_lod;
        u32 const collision_lod = runner_.empty() ? usual_lod
                                                  : runner_.startup().collision_lod.value_or(usual_lod);
        physics_.init(cpu.logical_processors > cpu.physical_cores
                          ? cpu.logical_processors - cpu.physical_cores
                          : 0u,
                      collision_lod);
        physics_.set_flight([this](span<physics::ShipStep> ships, u64 step, f64 seconds) {
            step_simulation(ships, step, seconds);
        });

        // The mods put the rest in the scene, the ship to sit in included.
        if (!start_game(runner_.empty() ? nullopt : runner_.startup().game))
        {
            return false;
        }

        log::info("scene: %zu entities, %zu renderables, %zu lights",
                  scene_.registry.view<Transform>().size(),
                  scene_.registry.view<Renderable>().size(), scene_.registry.view<Light>().size());

        // A scenario's baseline, before its own settings: animation pinned so
        // runs match, and no overlay since its numbers change every frame.
        // The limiter stays on: physics and flying advance one 60 Hz step a
        // frame so runs match, which is real time only at 60 fps. A scenario
        // nobody watches can turn it off and run faster to the same images.
        renderer_.set_taa(taa_);
        if (!runner_.empty())
        {
            remember_settings();
            start_scenario(0);
        }

        log::info("tonemap: %s (T cycles)", tonemap_name(renderer_.tonemap()));
        log::info("debug view: %s (keys 1-2 shade, 3-%u toggle windows, F1 toggles the UI)",
                  debug_view_name(renderer_.debug_view()), kDebugKeyCount);
        log::info("mouse: held for looking; Alt frees it for the UI and takes it back");
        log::info("jetpack: WASD move, Space/Ctrl up/down, Q/E roll, Shift fast, C slow, wheel scales speed");

        // Unless a scenario chose already.
        if (!runner_.running())
        {
            set_movement(home_movement());
        }
        begin_menu();
        enable_contexts(runner_.running());

        return true;
    }

    bool App::swapchain_matches_window() const
    {
        i32vec2 const    size    = window_.pixel_size();
        VkExtent2D const current = swapchain_.extent();

        return static_cast<u32>(size.x) == current.width &&
               static_cast<u32>(size.y) == current.height;
    }

    SwapchainRebuild App::rebuild_swapchain()
    {
        i32vec2 const size = window_.pixel_size();

        // Zero on either axis is not a legal extent. Happens while minimised
        // and transiently mid-drag on some window managers; the surface can
        // say so too when the window does not, which recreate() checks.
        SwapchainRebuild rebuilt = size.x == 0 || size.y == 0 ? SwapchainRebuild::NoArea : swapchain_.recreate(size);
        if (rebuilt == SwapchainRebuild::Done && !renderer_.on_swapchain_changed(swapchain_))
        {
            rebuilt = SwapchainRebuild::Failed;
        }

        swapchain_stale_ = rebuilt == SwapchainRebuild::NoArea;
        if (rebuilt == SwapchainRebuild::Failed)
        {
            log::error("the swapchain could not be rebuilt; stopping");
        }
        return rebuilt;
    }

    int App::run()
    {
        bool running = true;

        while (running)
        {
            // First, so input is polled as late as possible before the frame
            // that uses it.
            f64 const slept_ms = limiter_.wait(limit_frames_);

            FrameEvents const events = window_.poll();

            if (events.quit_requested && may_quit())
            {
                running = false;
                continue;
            }

            // While a scenario runs, the keyboard and mouse change nothing
            // but quitting and copying the camera: the machine is shared,
            // and a stray key would change a capture. Only the engine
            // context is enabled under one.
            bool const scripted = runner_.running();

            // This frame's events as actions, in the contexts last frame left
            // enabled.
            input_.update();

            // Pressing a key to bind it presses nothing else, Escape
            // included.
            bool const binding = show_ui_ && show_input_window_ && input_window_.capturing();
            if (input_.fired(actions_.quit) && !binding)
            {
                if (!saves_games_)
                {
                    running = false;
                    continue;
                }
                toggle_menu();
            }

            // A game in place of this one, among others, so before anything
            // of the frame.
            if (menu_request_.has_value())
            {
                bool const go_on = act_on(*std::exchange(menu_request_, nullopt));
                if (!go_on || faulted_)
                {
                    running = false;
                    continue;
                }
            }

            focused_ = events.focus_gained || (focused_ && !events.focus_lost);

            if (window_.minimized())
            {
                // Nothing presentable; block rather than spin. The gap is not
                // a frame, so do not let it register as one.
                SDL_WaitEvent(nullptr);
                last_frame_.reset();
                last_tick_.reset();
                limiter_.reset();
                continue;
            }

            // A resize event fires once at startup for the initial size, and
            // again for any move between displays. Rebuilding an identical
            // swapchain is wasteful, so compare before acting.
            // One that could not be rebuilt for want of an area is tried again
            // every frame, and nothing is drawn to it meanwhile.
            if (swapchain_stale_ || (events.resized && !swapchain_matches_window()))
            {
                device_.wait_idle();
                SwapchainRebuild const rebuilt = rebuild_swapchain();
                if (rebuilt != SwapchainRebuild::Done)
                {
                    running = rebuilt != SwapchainRebuild::Failed;
                    continue;
                }
            }

            // f64: the scene integrates animation over session-long times, and
            // f32 seconds lose millisecond resolution after a few hours.
            f64 const seconds =
                fixed_time_.value_or(static_cast<f64>(log::elapsed_ms()) / 1000.0);

            // Wall-clock time since this same point last iteration, for flying
            // and exposure adaptation. Stamp to stamp at one fixed point in
            // the loop, so it spans exactly one whole frame; measuring from
            // where the previous draw() returned would span only the poll and
            // the UI, a jittering sliver of it. Clamped, so a hitch does not
            // fling the camera. Not pinned with animation: a pinned camera
            // still has to move at a real speed when flown.
            auto const tick  = std::chrono::steady_clock::now();
            f64        delta = 0.0;
            if (last_tick_.has_value())
            {
                delta = std::min(std::chrono::duration<f64>(tick - *last_tick_).count(),
                                 kMaxFrameSeconds);
            }
            last_tick_ = tick;

            // Flown first, by the user or the scenario: the camera is an
            // entity, and Scene::update is what composes its world transform
            // for this frame.
            // A scenario's steps inject actions, so they run before the
            // actions are acted on.
            bool capturing = false;
            walk_input_    = {};
            if (scripted)
            {
                // Before the step, whose own value for an action wins.
                for (auto const& [action, value] : held_actions_)
                {
                    input_.inject(action, value);
                }
                capturing = tick_scenario();
                if (runner_.running() && runner_.out_of_steps() && !finish_scenario())
                {
                    running = false;
                    continue;
                }
            }
            if (!binding)
            {
                handle_engine_actions();
            }

            if (!scripted)
            {
                capture_mouse();
                if (movement_ == Movement::Jetpack)
                {
                    fly(delta);
                }
            }
            if (movement_ == Movement::Walk)
            {
                read_walk_input();
            }
            if (movement_ == Movement::Seat)
            {
                // The mouse is the seat context's, on while the mouse is held;
                // a stick's look is the ship's, and always on. A scenario
                // steps by the frame, so its runs match.
                seat_.zoom(input_.active(actions_.zoom), scripted ? 1.0 / kScenarioStepHz : delta);
                seat_.look(input_.axis2(actions_.look));
                seat_.place(scene_.registry.get<Transform>(scene_.camera),
                            scene_.registry.get<Camera>(scene_.camera));
            }
            send_input();
            enable_contexts(runner_.running());
            assets_.update();
            // Finished terrain chunks become meshes here, and the octree picks
            // the chunks this camera wants and swaps them in and out, all
            // before the scene composes world transforms. It reads the
            // camera's world transform from the last update, a frame behind.
            // In space there is none, and its ground textures are not loaded.
            pool_.drain();
            if (scene_kind_ == SceneKind::Field)
            {
                terrain_.update(scene_, assets_, pool_);
            }

            // Walking, the mouse turns the character and the keys ask it for
            // a velocity, which the steps below walk.
            if (movement_ == Movement::Walk)
            {
                if (optional<physics::CharacterState> const character = physics_.character())
                {
                    f64vec3 const move = walk_.steer(walk_input_, character->up);
                    physics_.set_character_input(physics::CharacterInput{.move = move, .jump = walk_input_.jump});
                }
            }

            // After the drain, which adds finished collision chunks; before
            // Scene::update, which composes the Transforms it writes. A
            // scenario steps once a frame, so its runs match.
            physics_.hold_orbits(scripted && !run_orbits_);
            physics_.update(scene_.registry, pool_, delta, scripted);

            autosave(delta);

            // A mod threw, over the input, in a step or as a scenario began.
            if (faulted_)
            {
                running = false;
                continue;
            }

            // The eye over where the character's feet are now, between the
            // last two steps like every body.
            if (movement_ == Movement::Walk)
            {
                if (optional<physics::CharacterState> const character = physics_.character())
                {
                    walk_.place(scene_.registry.get<Transform>(scene_.camera), character->feet, character->up);
                }
            }
            renderer_.set_terrain_palette(terrain_.palette());
            scene_.update(seconds, assets_);
            if (stop_for_mistake())
            {
                running = false;
                continue;
            }

            // Colliders for model parts spawned by the update, at the world
            // transforms it composed, before the next frame's step. All at
            // once, when the last model is in: made in the batches the files
            // happen to load in, things come to rest a hair apart.
            if (!scene_.spawning())
            {
                physics_.add_static_colliders(scene_.registry);
            }

            draw_ui();
            using Instruments = instruments::Instruments;
            Instruments::Result const instruments =
                instruments_.update(scene_, scripted ? 1.0 / kScenarioStepHz : delta, *mods_, !assets_.idle());
            if (instruments == Instruments::Result::Faulted)
            {
                stop_for_fault();
                running = false;
                continue;
            }
            renderer_.set_instruments(instruments == Instruments::Result::Drawn ? &instruments_ : nullptr);

            // After the UI, whose checkboxes may have changed what is shown,
            // and from the world transforms the update just composed.
            collect_debug_lines();

            // With animation pinned, exposure jumps straight to the metered
            // value, so two runs' captures match however long each took to
            // start.
            renderer_.set_frame_time(delta, fixed_time_.has_value());

            // Read back from the renderer rather than grabbed off the
            // desktop, so other windows and the compositor cannot get in.
            if (capturing)
            {
                renderer_.request_capture();
            }

            FrameResult const result = renderer_.draw(swapchain_, scene_, assets_, &ui_);

            // A step counts the frames drawn while it runs; one that was not
            // drawn is retried, a capture included.
            if (result == FrameResult::Ok && runner_.waiting())
            {
                if (capturing)
                {
                    finish_capture();
                }
                else
                {
                    runner_.count_frame();
                }
            }

            switch (result)
            {
            case FrameResult::Ok:
            {
                // Wall clock, not `seconds`: a scenario pins animation,
                // not the passage of real time the stats are measuring.
                auto const now = std::chrono::steady_clock::now();
                if (last_frame_.has_value())
                {
                    f64 const frame_ms =
                        std::chrono::duration<f64, std::milli>(now - *last_frame_).count();
                    f64 const stamp =
                        std::chrono::duration<f64>(now.time_since_epoch()).count();
                    // The limiter's sleep is idle time, like the renderer's
                    // blocking, and must not count as CPU busy.
                    stats_.record(stamp, frame_ms, renderer_.blocked_ms() + slept_ms,
                                  renderer_.gpu_timings());
                }
                last_frame_ = now;
                break;
            }

            case FrameResult::OutOfDate:
                // Physics has stepped, and the scenario's step has not
                // counted it: a moving ship is a frame further on.
                if (runner_.running())
                {
                    log::warn("scenario: a frame was not presented; captures of what moves may differ");
                }
                device_.wait_idle();
                if (rebuild_swapchain() == SwapchainRebuild::Failed)
                {
                    running = false;
                }
                break;

            case FrameResult::Error:
                log::error("frame failed; stopping");
                running = false;
                break;
            }
        }

        // Still being played if it was not the player who ended the run: the
        // device was lost, say. The game itself is as good as ever.
        if (universe_.has_value() && !faulted_)
        {
            save_universe();
        }

        // Everything below unwinds through destructors; they must not run
        // while the GPU is still reading the resources they free.
        device_.wait_idle();
        if (runner_.report_failures() || faulted_)
        {
            return EXIT_FAILURE;
        }
        log::info("shutting down");
        return EXIT_SUCCESS;
    }
}
