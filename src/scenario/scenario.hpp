#pragma once

#include "render/movement.hpp"
#include "render/scene_kind.hpp"
#include "render/view_options.hpp"

#include <filesystem>
#include <variant>

// A scenario is a JSON file the engine runs instead of waiting for input:
// settings, then a list of steps -- settle, move the camera, freeze the
// terrain, capture -- executed one after another, then quit. It is how
// captures are taken and compared, reproducibly and readably.
namespace encke::scenario
{
    // What the engine can be set to, at startup and by a `set` step. Every
    // field is optional: absent leaves the engine as it is.
    struct Settings
    {
        optional<bool>    ui;            // the overlay; captures want it off
        // The frame stats window, within the overlay: timings, which differ
        // on every run, so a capture of the overlay wants it off.
        optional<bool>    stats;
        optional<bool>    taa;
        optional<bool>    geomorph;      // off draws every chunk at its own vertices
        optional<bool>    lamps;         // off, no lamp is lit, a ship's or the field's
        optional<bool>    frame_limit;   // the 60 fps CPU limiter
        optional<Tonemap> tonemap;
        // Pins the exposure the frame is tonemapped at; metering still runs.
        optional<f32>     ev100;
        optional<DebugView> shading;
        // Replaces the set of open debug windows. They draw only with the UI.
        optional<vector<DebugWindow>> windows;
        // Animation's clock, pinned. A scenario always runs pinned, at 0
        // unless this says otherwise.
        optional<f64>     time;

        // Debug drawing, over the frame after tonemap: the wireframe, every
        // collision shape, and the box of every terrain chunk drawn.
        optional<Wireframe> wireframe;
        optional<bool>      collision;
        optional<bool>      octree;

        // On foot, a character standing where the camera is, flying, or in
        // the pilot's seat of the space scene's ship. A scenario starts
        // flying.
        optional<Movement> movement;

        // Lets what is in space go along its orbit. A scenario holds it, since a
        // `settle` takes another number of frames on every run and a ship in low
        // orbit makes 128 m a frame: velocities are there, and thrust changes
        // them, but the Earth stands still under her. Turned on, no `settle`
        // passes, and frames count from there.
        optional<bool> orbits;

        // The pilot stays in the seat whatever the camera does, and their actions
        // with the ship: to see her burn from outside.
        optional<bool> helm;

        // Startup only: the scene to build. A scenario's is the field unless
        // this says otherwise.
        optional<SceneKind> scene;

        // Refused in a `set` step: what the game puts in the scene, by the name
        // of its file in the game mod's scenes/, in place of the one named as
        // the scene is. A name with no file stops the engine. Files that differ
        // in it can share a process.
        optional<string> game;

        // Startup only, and the first file's counts: a set of the tests' mods,
        // the folder of that name in test-mods/, in place of the game's own. In
        // "game" the guides' examples are beside the game.
        optional<string> mods;

        // Startup only; refused in a `set` step. The UI draws through the
        // sRGB swapchain view as a GPU without the mutable-format extension
        // would.
        optional<bool> srgb_ui;

        // Startup only: the terrain LOD rigid bodies collide with, in place
        // of physics.json's collision_lod.
        optional<u32> collision_lod;
    };

    // Waits until nothing is streaming: the terrain shows the leaves the
    // camera wants (unless frozen), every asset has landed, and every rigid
    // body is in the simulation and asleep. At least
    // `min_frames` frames pass first, since a camera move reaches the octree
    // a frame late. It ends on a tick of the ships' systems, so that what
    // follows falls at the same place between two ticks on every run. Fails
    // the scenario after `timeout_frames`.
    struct Settle
    {
        u32 min_frames     = 10;
        u32 timeout_frames = 36'000;
    };

    // Discards TAA's history, waits one jitter cycle so the image does not
    // depend on the frames before, and writes the frame as a PNG under the
    // run's output folder. It does not settle; put a `settle` before it.
    struct Capture
    {
        string file;
    };

    // Places the camera at `position` looking at `target`, its up toward
    // `up`, all in the test scene's frame: metres from its origin, +Y away
    // from the ground there. In the space scene the camera rides with the
    // ship, and all three are in the ship's frame. Refused in the seat, which
    // holds the camera.
    struct Camera
    {
        array<f64, 3> position{};
        array<f64, 3> target{};
        array<f64, 3> up{{0.0, 1.0, 0.0}};
    };

    // Moves the camera by `velocity`, metres per second in the test scene's
    // frame, at a fixed 60 steps
    // a second for `frames` frames. The octree stays live unless frozen, so
    // what has swapped by the end depends on timing.
    struct Fly
    {
        array<f64, 3> velocity{};
        u32           frames = 60;
    };

    struct Wait
    {
        u32 frames = 1;
    };

    // Walks the character for `frames` physics steps, one a frame, as the
    // keys would: `move` is right and forward, each -1 to 1, relative to
    // where it faces; `jump` and `sprint` held throughout. It drives the
    // walk_move, jump and sprint actions, as `action` steps would. A frame waiting
    // for new ground takes no step and does not count, so the walk goes as
    // far on every run. Fails unless the movement is walk. Put a `settle`
    // after it to wait for the character to stand still.
    struct Walk
    {
        array<f64, 2> move{};
        u32           frames = 60;
        bool          jump   = false;
        bool          sprint = false;
    };

    // Holds an action at `value` for `frames` frames, in place of the
    // devices, which a scenario ignores: one number for a bool or 1D action,
    // up to three for the rest. A bool action fires on the first frame, so
    // `{ "op": "action", "action": "toggle_jetpack" }` presses X once. The
    // action is looked up when the step runs; an unknown one fails it. With
    // `hold` it stays at `value` through the steps after it, until another
    // step for the same action, or the scenario's end.
    struct Action
    {
        string      action;
        vector<f32> value{1.0f};
        u32         frames = 1;
        bool        hold   = false;
    };

    enum class Shape
    {
        Box,
        Sphere,
    };

    // Dynamic bodies, a grid of `count` of them `spacing` metres apart,
    // centred on `position`, in the test scene's frame. A box is
    // `size` metres; a sphere's diameter is size's x. Each is turned by
    // `tilt` degrees about an axis that differs from body to body, the same
    // on every run, so they do not land flat. They wait in the air until the
    // ground under them is built, then fall; `settle` waits for them to
    // sleep.
    struct Spawn
    {
        Shape         shape = Shape::Box;
        array<f64, 3> position{};
        array<f64, 3> size{{0.5, 0.5, 0.5}};
        array<u32, 3> count{{1, 1, 1}};
        array<f64, 3> spacing{{1.0, 1.0, 1.0}};
        f64           tilt = 0.0;
    };

    // Places a glTF, `file` under assets/, to be looked at: `position` in the
    // test scene's frame and upright in it, colliding with nothing, until the
    // scenario ends. `indoors` lights it as a ship's cabin is, by one flat
    // ambient and no sun. Put a `settle` after it to wait for it to load.
    struct PlaceModel
    {
        string        file;
        array<f64, 3> position{};
        bool          indoors = false;
    };

    // Adds a spot lamp at `position` shining at `target`, both in the test
    // scene's frame, until the scenario ends. It casts shadows, while it is among
    // the nearest few that do. Nothing is drawn where it is. `intensity` is in
    // candela, `colour` sRGB, `angle` degrees from its axis to the edge of its
    // cone, and `radius` the metres past which it lights nothing.
    struct PlaceLight
    {
        array<f64, 3> position{};
        array<f64, 3> target{};
        array<f32, 3> colour{{1.0f, 1.0f, 1.0f}};
        f32           intensity = 10'000.0f;
        f64           angle     = 45.0;
        f32           radius    = 20.0f;
    };

    // Has a display of the ship the player is aboard show a page, whichever seat
    // it is at: "copilot_mfd_left", say, and "base:orbit". It stays until something
    // else changes it. A display or a page there is none of fails the step.
    struct ShowPage
    {
        string display;
        string page;
    };

    // Turns a knob of that ship: "battery", say, to "ON". Which there are is in
    // the ship's file. One, or a position, there is none of fails the step.
    struct TurnKnob
    {
        string knob;
        string to;
    };

    // Turns the pilot's head, from straight ahead: degrees left and up. The
    // middle of the view is what "press" presses. Fails out of the seat.
    struct Look
    {
        f64 left = 0.0;
        f64 up   = 0.0;
    };

    // Saves the game beside the captures, in saves/, and goes on from that
    // save in a new game, as a player's menu does: one save for a scenario,
    // the last. The camera stays in the seat or on the jetpack, whichever it
    // was, and starts over there. The lever stays where the actions hold it. In
    // the space scene only, or the step fails. Put a `settle` after a load.
    struct SaveGame {};
    struct LoadGame {};

    // Frozen, the octree selects and swaps nothing: what is on screen stays
    // while the camera moves, for looking at seams from where it did not
    // choose its chunks.
    struct FreezeTerrain {};
    struct ThawTerrain {};

    // Ends the scenario and leaves the engine running under the user's
    // control, where the end would otherwise quit.
    struct Interactive {};

    using Step = std::variant<Settle, Capture, Camera, Fly, Wait, FreezeTerrain, ThawTerrain,
                              Interactive, Settings, Spawn, Walk, Action, PlaceModel, PlaceLight,
                              ShowPage, TurnKnob, Look, SaveGame, LoadGame>;

    struct Scenario
    {
        string       name;
        Settings     settings;
        vector<Step> steps;
    };

    // Reads and validates a scenario file; logs what is wrong and where.
    optional<Scenario> load(std::filesystem::path const& path);

    // The same, from text; `source` names it in errors.
    optional<Scenario> parse(string_view text, string_view source);

    // One step as a single line of JSON, as a scenario file holds it.
    string to_json(Step const& step);

    // A step's `op`, for the log.
    string_view op_name(Step const& step);
}
