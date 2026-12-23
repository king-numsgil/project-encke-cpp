#include "core/pch.hpp"

#include "input/engine_actions.hpp"

namespace encke::input
{
    optional<std::pair<EngineActions, EngineContexts>> find_engine_actions(InputMap const& map)
    {
        bool           ok = true;
        EngineActions  actions{};
        EngineContexts contexts{};
        auto const need = [&](ActionId& id, string_view name, ActionType type) {
            optional<ActionId> const found = map.require(name, type);
            ok                             = ok && found.has_value();
            id                             = found.value_or(ActionId{});
        };
        auto const want_context = [&](ContextId& id, string_view name) {
            optional<ContextId> const found = map.require_context(name);
            ok                              = ok && found.has_value();
            id                              = found.value_or(ContextId{});
        };

        need(actions.quit, "quit", ActionType::Bool);
        need(actions.toggle_ui, "toggle_ui", ActionType::Bool);
        need(actions.freeze_terrain, "freeze_terrain", ActionType::Bool);
        need(actions.copy_camera, "copy_camera", ActionType::Bool);
        need(actions.cycle_wireframe, "cycle_wireframe", ActionType::Bool);
        need(actions.toggle_collision, "toggle_collision", ActionType::Bool);
        need(actions.toggle_octree, "toggle_octree", ActionType::Bool);
        need(actions.toggle_input_window, "toggle_input_window", ActionType::Bool);
        need(actions.cycle_tonemap, "cycle_tonemap", ActionType::Bool);
        need(actions.free_mouse, "free_mouse", ActionType::Bool);
        for (size_t key = 0; key < actions.debug.size(); ++key)
        {
            need(actions.debug[key], "debug_" + std::to_string(key + 1), ActionType::Bool);
        }
        need(actions.toggle_jetpack, "toggle_jetpack", ActionType::Bool);
        need(actions.look, "look", ActionType::Axis2D);
        need(actions.walk_move, "walk_move", ActionType::Axis2D);
        need(actions.sprint, "sprint", ActionType::Bool);
        need(actions.jump, "jump", ActionType::Bool);
        need(actions.fly_move, "fly_move", ActionType::Axis3D);
        need(actions.fly_roll, "fly_roll", ActionType::Axis1D);
        need(actions.fly_speed, "fly_speed", ActionType::Axis1D);
        need(actions.fly_fast, "fly_fast", ActionType::Bool);
        need(actions.fly_slow, "fly_slow", ActionType::Bool);
        need(actions.attitude, "attitude", ActionType::Axis3D);
        need(actions.thrust, "thrust", ActionType::Axis1D);
        need(actions.strafe, "strafe", ActionType::Axis2D);
        need(actions.toggle_flight_assist, "toggle_flight_assist", ActionType::Bool);
        need(actions.boost, "boost", ActionType::Bool);
        need(actions.zoom, "zoom", ActionType::Bool);
        need(actions.next_page[0], "next_page_left", ActionType::Bool);
        need(actions.next_page[1], "next_page_centre", ActionType::Bool);
        need(actions.next_page[2], "next_page_right", ActionType::Bool);

        want_context(contexts.engine, "engine");
        want_context(contexts.debug, "debug");
        want_context(contexts.on_foot, "on_foot");
        want_context(contexts.jetpack, "jetpack");
        want_context(contexts.ship, "ship");
        want_context(contexts.seat, "seat");

        if (!ok)
        {
            return nullopt;
        }
        return std::pair{actions, contexts};
    }
}
