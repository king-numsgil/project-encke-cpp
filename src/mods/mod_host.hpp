#pragma once

#include "mods/wire.generated.hpp"

#include <filesystem>

namespace encke::mods
{
    struct ModPaths
    {
        // ModHost.dll and Encke.Api.dll.
        std::filesystem::path managed;

        // A folder for each mod.
        std::filesystem::path mods;

        // Both beside the executable, where the build puts them.
        static ModPaths beside_executable();
    };

    // What the mods build a game's world in, during ModHost::start_sim. What
    // they pass is checked already; pointers in it hold during the call only.
    class World
    {
    public:
        virtual ~World() = default;

        virtual void add_star(wire::StarSpawn const& star) = 0;
        virtual void add_body(wire::BodySpawn const& body) = 0;
        virtual void add_ship(wire::ShipSpawn const& ship) = 0;

        // As EngineApi's on_ground.
        virtual bool on_ground(wire::GroundPose& pose) = 0;
    };

    // What the mods write with and measure text by, as EngineApi's add_font and
    // font_step.
    class Fonts
    {
    public:
        virtual ~Fonts() = default;

        virtual i32 add(string_view file)           = 0;
        virtual f32 step(i32 font, u32 character) = 0;
    };

    // One file of a universe that was saved, as SaveInfo.
    struct Save
    {
        string folder;
        i32    older = 0;   // 0 as it was left, 1 and up the saves before
        string name;
        string when;
        string problem;   // why it cannot be loaded, or empty
        string note;      // what to know before loading it, or empty
    };

    enum class SaveResult
    {
        Saved,
        Failed,    // not written, logged; the save before it stands
        Faulted,   // a mod threw, and the game is to stop
    };

    // The engine's functions, for .NET to call.
    wire::EngineApi const& engine_api();

    // The mods, the game among them, and the .NET that runs them. main() owns
    // it, outside the App: the mods load before there is a window and hear of
    // the end while the App still stands, and .NET ends the process once the
    // App is gone. docs/mods.md has the order. Main thread only.
    class ModHost
    {
    public:
        ModHost() = default;

        ModHost(ModHost const&)            = delete;
        ModHost& operator=(ModHost const&) = delete;

        // Starts .NET and loads every mod. False if any of it failed, having
        // logged why; the game is a mod, so there is no going on without.
        // The tests pass an `engine` of their own to see what mods call.
        bool start(ModPaths const& paths, wire::EngineApi const& engine = engine_api());

        // Every action of the bindings, in the order of ClientInput's values.
        // Before start_client(), and again whenever they change.
        void set_actions(span<wire::ActionName const> names) const;

        // Begins a game: new simulation halves of the mods, which put what is
        // in `scene` (--scene's names) into `world`, then, on all but a
        // server, new client halves, which draw the pages of `displays`, those
        // of `ship`, by its id, 0 for none. Both may be called again, for
        // another game. False if a mod threw; fault() has it. `world` may be
        // null, for tests whose engine never asks for it, and so may `images`,
        // which the files of the pictures that pages draw are added to: a
        // DrawCommand's image is the place in there.
        bool start_sim(string_view scene, World* world) const;
        bool start_client(u32 ship, span<wire::DisplayInfo const> displays, vector<string>* images = nullptr) const;

        // Where fonts come from, from before start_client() until the last
        // draw_client(), and null from when they are gone.
        static void set_fonts(Fonts* fonts);

        // Which folder the universes are in, before any of the calls below.
        void set_saves(std::filesystem::path const& directory) const;

        // Every universe, the last saved first, each followed by its older
        // saves.
        vector<Save> saves() const;

        // A folder for a new universe of that name, or empty if the name will
        // not do. Nothing is made until it is saved.
        string new_universe(string_view name) const;

        // Saves the game between two steps: `now` has every ship, flown or
        // not, and as its number the steps so far.
        SaveResult save(wire::SimStep const& now, string_view folder, string_view name) const;

        // Reads a save, for the next start_sim() to go on from. The game that
        // runs is left alone. False if it cannot be loaded, which is logged.
        // forget_save() takes that back.
        bool read_save(string_view folder, i32 older) const;
        void forget_save() const;

        // The universe and its older saves. False if it could not, logged.
        bool delete_save(string_view folder) const;

        // Has one of those displays show a page, both by name, from the next
        // step on. False if there is no such display or page.
        bool show_page(string_view display, string_view page) const;

        // Has a knob of `ship` turned to one of its positions, both by name,
        // likewise. False if there is no such knob or position.
        bool turn_knob(string_view knob, string_view position) const;

        // The player's input, each frame before its steps, and a step of the
        // simulation, into the ships of which goes what it decided. False as
        // for draw_client().
        bool send_input(wire::ClientInput const& input) const;
        bool step_sim(wire::SimStep const& step) const;

        // Has the pages drawn, into the frame's displays, where they stay
        // until the next call. False if one threw: the game is to stop, and
        // fault() says why.
        bool draw_client(wire::ClientFrame const& frame) const;

        // All that .NET could tell of the exception that made one of the
        // above fail, for a crash report. Empty if none did: mistakes in a
        // mod.json are in the log only.
        static string const& fault();

        // Tells the mods the game is ending. False if one threw. Nothing if
        // they never loaded.
        bool shutdown();

        // Ends the process, in place of returning from main: .NET's handlers
        // for a process ending run only this way. Everything in main's scope
        // is left undestroyed, so whatever must be torn down already is.
        [[noreturn]] void exit(int code);

    private:
        wire::ManagedApi managed_{};
    };
}
