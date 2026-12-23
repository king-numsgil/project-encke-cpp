#pragma once

#include "input/input_map.hpp"

namespace encke::input
{
    // Every action the engine reads itself, by the name the bindings give it;
    // the mods read the rest, such as the ship's, by name (App::send_input). An
    // action added to a map shifts the ids after it, so these are looked up
    // again whenever the map changes.
    struct EngineActions
    {
        ActionId quit, toggle_ui, freeze_terrain, copy_camera, cycle_wireframe, toggle_collision,
            toggle_octree, toggle_input_window, cycle_tonemap, free_mouse;
        array<ActionId, 6> debug;   // keys 1 to 6

        ActionId toggle_jetpack, look;
        ActionId walk_move, sprint, jump;
        ActionId fly_move, fly_roll, fly_speed, fly_fast, fly_slow;
        ActionId zoom;

        // The left, the centre and the right display.
        array<ActionId, 3> next_page;
    };

    struct EngineContexts
    {
        ContextId engine, debug, on_foot, jetpack, ship, seat;
    };

    // Both, looked up in `map`. Nullopt, with every missing or mistyped one
    // logged, if any is not there.
    optional<std::pair<EngineActions, EngineContexts>> find_engine_actions(InputMap const& map);
}
