#pragma once

#include <chrono>
#include <filesystem>

#include "assets/asset_manager.hpp"
#include "input/engine_actions.hpp"
#include "input/input_system.hpp"
#include "platform/frame_limiter.hpp"
#include "platform/joysticks.hpp"
#include "platform/window.hpp"
#include "physics/physics_world.hpp"
#include "platform/worker_pool.hpp"
#include "render/fly_camera.hpp"
#include "render/movement.hpp"
#include "render/pointing.hpp"
#include "render/renderer.hpp"
#include "render/scene.hpp"
#include "render/scene_kind.hpp"
#include "render/seat_camera.hpp"
#include "render/view_options.hpp"
#include "render/walk_camera.hpp"
#include "scenario/runner.hpp"
#include "scenario/scenario.hpp"
#include "terrain/octree.hpp"
#include "ui/imgui_layer.hpp"
#include "ui/input_window.hpp"
#include "ui/instruments/instruments.hpp"
#include "ui/stats_window.hpp"
#include "ui/universe_menu.hpp"
#include "vulkan/allocator.hpp"
#include "vulkan/context.hpp"
#include "vulkan/device.hpp"
#include "vulkan/swapchain.hpp"

namespace encke
{
    struct AppOptions
    {
        // `--scenario path`, once or more: run each file's steps in turn, in
        // one process, then quit.
        vector<std::filesystem::path> scenarios;
        // `--out dir`: where captures go. With one scenario, the folder
        // itself; with several, <dir>/<name> for each. By default
        // out/<name> beside each file.
        optional<std::filesystem::path> output;
        // `--scene`: what to start in. Scenarios name their own.
        SceneKind scene = SceneKind::Space;
    };

    // In eight files: app.cpp starts it and runs the frame, app_input.cpp has
    // the bindings and what the engine's actions do, app_movement.cpp the
    // camera, app_ui.cpp the overlay and debug lines, app_scenario.cpp what a
    // scenario's settings and steps do, app_mods.cpp what the mods are told
    // and asked each frame, app_saves.cpp the universes and their menu, and
    // app_crash.cpp the report of a mod's exception.
    class App
    {
    public:
        App() = default;
        ~App();

        App(App const&)            = delete;
        App& operator=(App const&) = delete;
        App(App&&)                 = delete;
        App& operator=(App&&)      = delete;

        // `mods` has loaded, and outlives this.
        bool init(AppOptions const& options, mods::ModHost& mods);

        // The process's exit code: nonzero if a scenario step failed, or a
        // mod's exception stopped the game.
        int run();

        // The report of that exception, once written.
        optional<std::filesystem::path> const& crash_report() const { return crash_report_; }

    private:
        // Keys 1 and 2 pick how the frame is shaded; the keys after them
        // toggle one visualisation window each.
        static constexpr u32 kShadingModeCount = 2;
        static constexpr u32 kDebugKeyCount    = kShadingModeCount + kDebugWindowCount;

        // The frame rate a scenario's flying and fixed steps assume.
        static constexpr f64 kScenarioStepHz = 60.0;

        // How many physics steps a tick of the ships' systems takes: the game
        // mod's SystemClock.StepsPerTick, on which a scenario's settle ends.
        static constexpr u64 kSystemTickSteps = 6;

        static constexpr f64 kAutosaveSeconds = 300.0;

        // -- app.cpp --

        // NoArea if the window has no drawable area, in which case the
        // swapchain is left alone, swapchain_stale_ is set and every frame
        // tries again without drawing, until it has. Failed, logged, if
        // there is then no swapchain at all, and the run is to stop.
        SwapchainRebuild rebuild_swapchain();

        bool swapchain_matches_window() const;

        // terrain.json's, so an App is made only after config::load().
        static terrain::OctreeSettings octree_settings();

        // -- app_scenario.cpp --

        void apply_settings(scenario::Settings const& settings);

        // Makes a scenario the one running: the scenario baseline (animation
        // pinned, no overlay), then its settings.
        void start_scenario(size_t index);

        // The settings to come back to, before the first scenario.
        void remember_settings();

        // Between two scenarios in one run: as close to a fresh start as the
        // world allows. Spawned bodies go, the character goes, a new game
        // puts its ships where they start, the terrain thaws, the camera
        // returns to its start pose and every setting to what it was before
        // the first scenario. The octree and the assets stay, which is the
        // point.
        void reset_for_next_scenario();

        // The current scenario has run out of steps: records whether it
        // failed, and starts the next. False when there is none.
        bool finish_scenario();

        // Runs the scenario's steps until one has to wait for a frame, before
        // anything this frame is updated. Returns whether this frame is to
        // be captured.
        bool                 tick_scenario();
        scenario::StepResult run_step(scenario::Step const& step);

        // The save and load steps. False if it failed, logged.
        bool keep_or_restore(bool save);

        // Rigid bodies, drawn with the scene's cube or sphere and crate.
        void spawn(scenario::Spawn const& spawn);

        // After a frame the scenario asked to capture has been drawn.
        void finish_capture();

        // Writes the frame the renderer just captured to `path` as a PNG.
        bool save_capture(std::filesystem::path const& path);

        // -- app_mods.cpp --

        // A game begins, at startup and for each scenario: new simulation and
        // client halves of every mod, which put its ships and all else in the
        // scene, in place of what the last game had there. Then the physics
        // takes the scene in. `scene` is what the game knows it as, which is
        // the scene's own name unless a scenario says another. False, and the
        // game is to stop, if a mod threw.
        bool start_game(optional<string> const& scene);

        // Tells the mods which actions there are, whenever that changes.
        void name_actions();

        // This frame's actions, and whether the player is in the seat, to the
        // mods' client halves, which answer with commands.
        void send_input();

        // Every physics step, before it: the mods' simulation halves take the
        // commands and say what the flown ships' engines do.
        void step_simulation(span<physics::ShipStep> ships, u64 step, f64 seconds);

        // Ships as .NET takes them, in ship_steps_, good until the next call.
        mods::wire::SimStep wire_step(span<physics::ShipStep const> ships, u64 step, f64 seconds);

        // -- app_saves.cpp --

        // A game that is kept: its folder among the saves, and what the
        // player calls it.
        struct Universe
        {
            string folder;
            string name;
        };

        // The menu to pick one, unless a scenario or the field was asked for,
        // which are never saved: Escape quits those at once.
        void begin_menu();

        // Whether that menu is up, before there is a universe. The game
        // behind it is a backdrop.
        bool choosing() const;

        // Escape, and going on with the game.
        void toggle_menu();
        void resume();

        // A game in place of the one that runs, in the same process: a new
        // one, or the save read last. False if a mod threw.
        bool new_game(optional<string> const& scene);

        // Writes the game that runs. If a mod threw, stops it.
        mods::SaveResult write_save(Universe const& universe);

        // The one being played. False if it was not saved, logged.
        bool save_universe();

        // Before another game or the end: saves it. False if that failed,
        // which the menu then says, once; asked again, it lets go.
        bool leave_universe();

        bool load_universe(string const& folder, i32 older);
        void create_universe(string const& name);
        void enter_universe(Universe universe);

        // What the menu asked for in the last frame. False to quit.
        bool act_on(UniverseMenu::Request const& request);

        // Whether the run may end: not until the universe is saved.
        bool may_quit();

        // Counts the time since the last save, and saves when it is due.
        void autosave(f64 seconds);

        // -- app_crash.cpp --

        // A mod's exception is stopping the game: sets faulted_, and writes
        // all that is known, beside the captures under a scenario and in the
        // user's folder otherwise. Only the first counts.
        void stop_for_fault();

        // The same if the scene found a mistake in what the mods gave it
        // (Scene::mistake). Whether it did.
        bool stop_for_mistake();

        // What the engine was doing, a line for each thing.
        string describe_state() const;

        // -- app_ui.cpp --

        void draw_ui();

        // Refills debug_lines_ with what the toggles below show, from this
        // frame's world transforms, and hands them to the renderer.
        void collect_debug_lines();

        // -- app_input.cpp --

        // A digit key, 0-based: a shading mode, or a debug window toggle.
        void on_debug_key(u32 key);

        // While looking, the mouse and movement keys drive the camera and the
        // UI ignores them: the mouse is held, hidden, reporting raw motion.
        void set_looking(bool looking);

        // Looking unless Alt has freed the mouse or the window lost focus,
        // in either movement. Never under a scenario.
        void capture_mouse();

        // The defaults, then the user's input.json if there is one, in the
        // user's folder (SDL_GetPrefPath: %APPDATA%\encke\ on Windows), run
        // by apply_bindings(). False if either does not
        // read or the result does not apply.
        bool load_input();

        // What bindings_ holds now, compiled, checked for every action and
        // context the engine reads, and swapped in. On any failure the map
        // running stays, and false. Called when the editor changes
        // anything.
        bool apply_bindings();

        // What the pilot points at: a display or panel of their own seat, and
        // where on it. Nullopt out of the seat.
        optional<Pointed> pointed_at() const;

        // What happens when one of the engine's actions fires.
        void handle_engine_actions();

        // For the next update: the engine always; its switches except under
        // a scenario; on foot or the jetpack while looking.
        void enable_contexts(bool scripted);

        // -- app_movement.cpp --

        void fly(f64 seconds);

        // On foot, a character standing where the camera is; the jetpack,
        // flying from where the character's or pilot's eyes were; or the
        // pilot's seat. False, and nothing changed, for one the scene has
        // no place for: walking in space, or a seat with no ship to fly.
        bool set_movement(Movement movement);

        // What the scene starts in and X comes back to from the jetpack: the
        // seat in space, on foot in the field.
        Movement home_movement() const;

        // The walking actions into walk_input_: the keys and the mouse while
        // looking, or a scenario's walk and action steps.
        void read_walk_input();

        // The camera at `eye` looking at `target`, metres from the scene's
        // origin, its up toward `up`.
        void place_camera(f64vec3 const& eye, f64vec3 const& target, f64vec3 const& up);

        // The frame scenario poses are in, as the camera's Transform sees
        // it: the scene's in the world, or, for a camera riding a ship, the
        // ship's own, which is where its Transform is already.
        struct Frame
        {
            f64vec3 origin{0.0};
            f64quat rotation{1.0, 0.0, 0.0, 0.0};
        };
        Frame camera_frame() const;

        // The camera's pose as a scenario step, rounded for reading.
        scenario::Camera camera_step() const;

        // Declaration order is destruction order reversed: UI, renderer,
        // swapchain, allocator, device, instance, window. The allocator must
        // outlive every buffer and image the renderer owns, and the UI's
        // backends need both the device and the SDL window.
        Window          window_;
        VulkanContext   vulkan_;
        VulkanDevice    device_;
        VulkanAllocator allocator_;
        VulkanSwapchain swapchain_;
        Renderer        renderer_;
        ImGuiLayer      ui_;

        // The swapchain does not fit the window and could not be rebuilt yet.
        bool swapchain_stale_ = false;

        // The game, among others; main's.
        mods::ModHost*                  mods_ = nullptr;
        optional<std::filesystem::path> crash_report_;
        bool                            faulted_ = false;

        // What is handed to them, kept so that a frame allocates nothing.
        vector<mods::wire::ActionValue> action_values_;
        vector<mods::wire::ShipStep>    ship_steps_;

        // The universe being played, if any, and whether this run has them.
        // What the menu asks waits for the top of the next frame.
        bool                            saves_games_ = false;
        optional<Universe>              universe_;
        UniverseMenu                    menu_;
        optional<UniverseMenu::Request> menu_request_;
        f64                             since_save_   = 0.0;
        bool                            leave_anyway_ = false;

        // The ship's displays and the dome's overlay.
        instruments::Instruments instruments_;

        StatsWindow stats_;
        bool        show_ui_    = !ENCKE_PACKAGED;   // F1 brings it up
        bool        show_stats_ = true;

        // After the window, so its devices close before SDL quits. F7 shows
        // them, and the bindings.
        Joysticks             joysticks_;
        bool                  show_input_window_ = false;
        InputWindow           input_window_;
        std::filesystem::path input_log_directory_;

        // Every key, mouse and joystick event, as actions. The ids are looked
        // up by apply_bindings(), again whenever the editor changes the map.
        input::Bindings       bindings_;
        u64                   applied_revision_ = 0;
        input::InputSystem    input_;
        input::EngineActions  actions_{};
        input::EngineContexts contexts_{};
        static_assert(std::tuple_size_v<decltype(input::EngineActions::debug)> == kDebugKeyCount,
                      "one debug_<n> action per key, in input::EngineActions and the bindings");

        array<bool, kDebugWindowCount> debug_windows_{};
        f32                            motion_gain_ = 5000.0f;

        // After the renderer, so destroyed before it; the renderer only reads
        // it during draw(). Its worker stops on destruction.
        AssetManager assets_;

        Scene     scene_;
        SceneKind scene_kind_ = SceneKind::Space;
        FlyCamera fly_;
        bool      looking_ = false;
        // Alt let go of the mouse, until Alt again; F7 opening lets go too.
        bool mouse_free_ = false;

        // home_movement() unless a scenario says otherwise; X takes the
        // jetpack. walk_input_ is this frame's, from the keys or a walk step.
        Movement   movement_ = Movement::Jetpack;
        SeatCamera seat_;
        WalkCamera walk_;
        WalkInput  walk_input_;
        bool       focused_ = true;

        terrain::TerrainOctree terrain_{octree_settings()};

        // Before the pool, so the pool's workers, whose collision jobs use
        // its samplers, stop first.
        physics::PhysicsWorld physics_;

        // Last, so its threads stop before anything above goes: completions
        // reach the scene and the assets, and jobs the builder's state.
        WorkerPool pool_;

        // Pins animation so captures are comparable; a scenario always does.
        optional<f64> fixed_time_;

        // Every scenario asked for, and the one being run.
        scenario::Runner runner_;

        // What reset_for_next_scenario() returns to, the settings as they were
        // before the first scenario, and the bodies scenarios have spawned
        // since, which it takes away.
        scenario::Settings   scenario_defaults_;
        vector<entt::entity> spawned_;

        // Actions a step left held, injected every frame until another
        // step takes them or the scenario ends.
        vector<std::pair<input::ActionId, f32vec3>> held_actions_;

        // The physics step a walk step ends at.
        u64 walk_until_ = 0;

        // The camera's pose when F2 froze the terrain, for F3 to copy.
        optional<scenario::Camera> frozen_pose_;

        // Temporal antialiasing, toggled in the stats window.
        bool taa_ = true;

        // Debug drawing: collision shapes (F5) and the octree's chunks (F6);
        // the wireframe (F4) is the renderer's. Rebuilt every frame.
        bool       show_collision_ = false;
        bool       show_octree_    = false;

        // Whether orbits go on under a scenario; without one they always do.
        bool run_orbits_ = false;
        DebugLines debug_lines_;

        // Wall-clock stamp of the previous completed frame, for frame time.
        optional<std::chrono::steady_clock::time_point> last_frame_;

        // Stamped at the top of each simulated frame; the gap between two is
        // the time step the camera and exposure advance by.
        optional<std::chrono::steady_clock::time_point> last_tick_;

        bool         limit_frames_ = true;
        FrameLimiter limiter_;
    };
}
