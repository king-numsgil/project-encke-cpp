#pragma once

#include "game/game.hpp"
#include "input/bindings.hpp"
#include "input/engine_actions.hpp"
#include "input/input_system.hpp"
#include "mods/mod_host.hpp"
#include "render/seat_camera.hpp"
#include "ui/instruments/flight_data.hpp"

#include <map>

namespace encke
{
    // The path of the player's ship about the body that pulls on her, metres
    // from its centre. Worked out here and not taken from Encke.Api's Orbit,
    // which the pages use, so that one checks the other.
    struct Path
    {
        f64 energy       = 0.0;   // J/kg, below zero for a closed one
        f64 eccentricity = 0.0;
        f64 lowest       = 0.0;
        f64 highest      = 0.0;   // infinite for an open one
    };

    // The game that ships, played without a window: the space scene, her real
    // models, the physics, the mods, and a pilot in the seat who works the
    // actions, turns their head and touches what they look at. A frame is one
    // step of the physics. Everything is loaded before the first, so the same
    // calls do the same things to the last bit.
    //
    // What goes wrong fails the test it is in.
    class PlayedGame
    {
    public:
        // In the game's space scene, or another of mods/base/scenes that is in
        // space, and with the guides' examples beside the game or without.
        explicit PlayedGame(optional<string> const& scene = nullopt, bool examples = false);
        ~PlayedGame();

        PlayedGame(PlayedGame const&)            = delete;
        PlayedGame& operator=(PlayedGame const&) = delete;

        void frames(u32 count);
        void seconds(f64 count);

        // Frames until `reached`, asked after each. Fails after `limit`
        // seconds of them. How many seconds it took.
        f64 until(function<bool()> const& reached, f64 limit);

        // A knob turned as by a scenario's step, and long enough for her
        // systems to have seen it.
        void turn(string_view knob, string_view position);

        // An action held at a value until let go.
        void hold(string_view action, f32vec3 value = f32vec3{1.0f});
        void let_go(string_view action);

        // The pilot looks there, degrees left and up of straight ahead, and
        // presses what is in the middle of their view.
        void touch(f64 left, f64 up);

        // Looks there and turns the wheel, in notches, + up.
        void scroll(f64 left, f64 up, f32 notches);

        void show(string_view display, string_view page);

        // All that a display says, its texts one after another with nothing
        // between them. Empty if it is dark.
        string text(string_view display) const;
        bool   says(string_view display, string_view what) const { return text(display).contains(what); }

        // Saved to a folder of this test's own, and that in place of the game
        // that runs, with the pilot back in the seat.
        void save();
        void load();

        instruments::FlightData flight() const;
        Path                    path() const;

        // Of the hull's quarters, the hottest and the coldest glow, kelvin.
        f64vec2 hull_kelvin() const;

        // Her start from cold and dark, by knob. power() has three banks on bus
        // A and one on B, with the avionics and the pilot's displays; torch()
        // comes after it, has both loops molten and flowing, on two pumps or
        // all four, and leaves only the lever to push.
        void power();
        void torch(bool every_pump);

        Game& game() { return game_; }

    private:
        void frame(u32 presses = 0);
        void load_models();
        void sit_down();

        mods::ModHost                      mods_;
        Game                               game_;
        input::Bindings                    bindings_;
        input::InputSystem                 input_;
        input::EngineActions               actions_{};
        SeatCamera                         seat_;
        std::map<u32, f32vec3>             held_;
        optional<std::filesystem::path>    saves_;
    };
}
