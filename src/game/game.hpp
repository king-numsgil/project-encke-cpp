#pragma once

#include "assets/asset_manager.hpp"
#include "mods/mod_host.hpp"
#include "physics/physics_world.hpp"
#include "platform/worker_pool.hpp"
#include "render/pointing.hpp"
#include "render/scene.hpp"
#include "render/scene_kind.hpp"
#include "terrain/octree.hpp"
#include "ui/instruments/pages.hpp"
#include "ui/paint/font.hpp"

namespace encke
{
    namespace input
    {
        class InputSystem;
        struct InputMap;
    }

    // The game without a window: the scene, its assets, the ground, the
    // physics, and the mods that say what is in it and fly it. App draws it
    // and gives it a player's input; the tests in tests/game run it bare.
    //
    // A frame calls, in this order, with whatever moves the camera or the
    // character between them:
    //   take_input()  the actions, to the mods
    //   load()        what the workers have finished
    //   step()        the physics, and the mods in each of its steps
    //   compose()     world transforms, and models that have come in
    //   draw_pages()  what the displays show
    //
    // Main thread only.
    class Game
    {
    public:
        // How many physics steps a tick of the ships' systems takes: the game
        // mod's SystemClock.StepsPerTick, on which a scenario's settle ends.
        static constexpr u64 kSystemTickSteps = 6;

        struct Setup
        {
            SceneKind scene = SceneKind::Space;

            // Threads that mesh terrain, at least 1, and Jolt's own, 0 to step
            // on the calling one alone.
            u32 workers         = 1;
            u32 physics_threads = 0;
            u32 collision_lod   = 0;

            // Whether something will draw it. Otherwise no texture is decoded,
            // and meshes are dropped once their colliders have been made.
            bool drawn = true;
        };

        // Only after config::load(), from which the terrain is made.
        Game();
        ~Game();

        Game(Game const&)            = delete;
        Game& operator=(Game const&) = delete;
        Game(Game&&)                 = delete;
        Game& operator=(Game&&)      = delete;

        // Before anything else. `mods` has loaded, and outlives this.
        // `on_fault`, which may be empty, is called once, when a mod threw or
        // made a mistake that stops the game, with all of it still whole;
        // ModHost::fault() has the exception.
        void attach(mods::ModHost& mods, function<void()> on_fault);

        // Builds the scene and starts the threads. Then start(). False, with a
        // line in the log, without the displays' font.
        bool init(Setup const& setup);

        // Whether that has happened. Nothing moves the ships any more, and the
        // run is to end.
        bool faulted() const { return faulted_; }

        // Stops the game for ModHost::fault(). Only the first counts.
        void stop();

        // A game begins: new simulation and client halves of every mod, which
        // put its ships and all else in the scene, in place of what the last
        // game had there. Then the physics takes the scene in. `name` is what
        // the mods know the scene as, which is the scene's own unless a
        // scenario says another. False, and faulted, if a mod threw.
        bool start(optional<string> const& name);

        // Another in place of the one that runs, or the save read last
        // (ModHost::read_save), with physics from nothing, as at startup. The
        // octree and the assets stay. No character may be walking.
        bool restart(optional<string> const& name);

        // Writes the game that runs, between two steps.
        mods::SaveResult save(string_view folder, string_view name);

        // Tells the mods which actions there are, before start() and whenever
        // that changes.
        void name_actions(input::InputMap const& map);

        // The player at this computer, for a frame.
        struct Player
        {
            bool              in_seat = false;
            optional<Pointed> pointed;          // a display of theirs, and where
            u32               presses = 0;      // of it
            f32               scroll  = 0.0f;   // over it, wheel notches, + up
        };

        // This frame's actions and that player to the mods' client halves,
        // which answer with commands.
        void take_input(input::InputSystem const& input, Player const& player);

        // Applies what the asset worker and the pool have finished, and has the
        // octree follow the camera.
        void load();

        // PhysicsWorld::update.
        void step(f64 seconds, bool fixed_frame);

        // Scene::update, at `seconds` on its clock, and colliders for models
        // whose parts it spawned, once the last is in.
        void compose(f64 seconds);

        // Pages::update, `seconds` after the last.
        void draw_pages(f64 seconds);

        // Declaration order is destruction order reversed. Whoever draws it
        // reads `assets` while drawing alone.
        AssetManager assets;
        Scene        scene;

        // Bodies put in the scene from outside the game, which restart() takes
        // away with it.
        vector<entt::entity> spawned;

        terrain::TerrainOctree terrain;

        // Before the pool, so the pool's workers, whose collision jobs use
        // its samplers, stop first.
        physics::PhysicsWorld physics;

        instruments::Pages pages;

        // What the pages write in, and measure by, whether or not they are
        // painted. A font stays once a game has asked for it.
        paint::Fonts fonts;

        // The pictures that the pages draw, by their numbers there
        // (DrawCommand::image). This game's alone.
        vector<TextureHandle> page_images;

        // Last, so its threads stop before anything above goes: completions
        // reach the scene and the assets, and jobs the builder's state.
        WorkerPool pool;

    private:
        // Every physics step, before it: the mods' simulation halves take the
        // commands and say what the flown ships' engines do.
        void step_ships(span<physics::ShipStep> ships, u64 step, f64 seconds);

        // Ships as .NET takes them, in ship_steps_, good until the next call.
        mods::wire::SimStep wire_step(span<physics::ShipStep const> ships, u64 step, f64 seconds);

        // Stops if the scene found a mistake in what the mods gave it
        // (Scene::mistake). Whether it did.
        bool stop_for_mistake();

        // `fonts`, as the mods reach them.
        class ModFonts final : public mods::Fonts
        {
        public:
            explicit ModFonts(paint::Fonts& fonts) : fonts_{fonts} {}

            i32 add(string_view file) override;
            f32 step(i32 font, u32 character) override;

        private:
            paint::Fonts& fonts_;
        };
        ModFonts mod_fonts_{fonts};

        mods::ModHost*   mods_ = nullptr;
        Setup            setup_;
        function<void()> on_fault_;
        bool             faulted_ = false;

        // What is handed to the mods, kept so that a frame allocates nothing.
        vector<mods::wire::ActionValue> action_values_;
        vector<mods::wire::ShipStep>    ship_steps_;
    };
}
