#pragma once

#include "mods/mod_host.hpp"

namespace encke
{
    // The menu over the game: at startup, to pick a universe, and on Escape
    // while playing one. ImGui, until the game has a UI of its own. It only
    // says what was asked for; App does it, before the next frame.
    class UniverseMenu
    {
    public:
        struct Request
        {
            enum class Kind
            {
                Resume,
                Load,     // folder, older
                New,      // name
                Save,
                Delete,   // folder
                Quit,
            };

            Kind   kind = Kind::Resume;
            string folder;
            i32    older = 0;
            string name;
        };

        // The universe being played, for the menu to say and not to delete.
        struct Playing
        {
            string_view folder;
            string_view name;
        };

        bool open() const { return open_; }

        // Opens it on the universes there are now, the last saved first.
        void show(vector<mods::Save> saves);
        void hide();

        // A line to show until the menu is next opened: what went wrong, or
        // what was done.
        void say(string message, bool wrong = true)
        {
            message_ = std::move(message);
            wrong_   = wrong;
        }

        // Every frame, between the ImGui layer's begin and end.
        optional<Request> draw(optional<Playing> const& playing);

    private:
        optional<Request> draw_universes(optional<Playing> const& playing);

        bool               open_ = false;
        vector<mods::Save> saves_;
        string             message_;
        bool               wrong_ = false;

        // The one whose Delete was pressed once.
        string deleting_;

        // What is typed for a new one, NUL-terminated for ImGui.
        array<char, 128> name_{};
    };
}
