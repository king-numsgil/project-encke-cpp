#include "core/pch.hpp"

#include "app.hpp"

#include "mods/mod_host.hpp"
#include "physics/ship_flight.hpp"

// What passes between the engine and the mods in a frame: the player's input
// before the physics, and every step of the simulation in it. The displays'
// pages are Instruments', and a mod's exception is app_crash.cpp's.
namespace encke
{
    namespace
    {
        // The player at this computer, until there are others.
        constexpr u32 kLocalPlayer = 1;
    }

    bool App::start_game()
    {
        array<mods::wire::DisplayInfo, instruments::kMfds.size()> const displays =
            instruments::Instruments::displays();
        if (!mods_->start_sim() || !mods_->start_client(displays))
        {
            stop_for_fault();
            return false;
        }
        return true;
    }

    void App::name_actions()
    {
        vector<mods::wire::ActionName> names;
        for (input::Action const& action : input_.map().actions)
        {
            names.push_back({.name = action.name.data(), .name_length = static_cast<i32>(action.name.size())});
        }
        mods_->set_actions(names);
    }

    void App::send_input()
    {
        if (faulted_)
        {
            return;
        }
        size_t const count = input_.map().actions.size();
        action_values_.resize(count);
        for (u32 index = 0; index < count; ++index)
        {
            input::ActionState const& state = input_.state(input::ActionId{index});
            action_values_[index]           = mods::wire::ActionValue{
                          .x      = state.value.x,
                          .y      = state.value.y,
                          .z      = state.value.z,
                          .fired  = state.fired,
                          .active = state.active,
            };
        }
        physics::ShipFlight const* const flight = scene_.registry.valid(scene_.ship)
                                                      ? scene_.registry.try_get<physics::ShipFlight>(scene_.ship)
                                                      : nullptr;
        if (!mods_->send_input(mods::wire::ClientInput{
                .actions      = action_values_.data(),
                .action_count = static_cast<i32>(count),
                .player       = kLocalPlayer,
                .ship         = flight != nullptr ? flight->id : 0u,
                .in_seat      = flight != nullptr && movement_ == Movement::Seat,
            }))
        {
            stop_for_fault();
        }
    }

    void App::step_simulation(span<physics::ShipStep> ships, u64 step, f64 seconds)
    {
        // The frame may have steps left after the one that threw: the ships
        // coast through those.
        if (faulted_)
        {
            return;
        }
        ship_steps_.clear();
        for (physics::ShipStep const& ship : ships)
        {
            ship_steps_.push_back(mods::wire::ShipStep{
                .ship           = ship.id,
                .boost          = ship.boost,
                .assist         = ship.assist,
                .velocity_x     = ship.velocity.x,
                .velocity_y     = ship.velocity.y,
                .velocity_z     = ship.velocity.z,
                .spin_x         = ship.spin.x,
                .spin_y         = ship.spin.y,
                .spin_z         = ship.spin.z,
                .acceleration_x = 0.0,
                .acceleration_y = 0.0,
                .acceleration_z = 0.0,
                .throttle       = ship.throttle,
            });
        }
        if (!mods_->step_sim(mods::wire::SimStep{
                .number     = step,
                .seconds    = seconds,
                .ships      = ship_steps_.data(),
                .ship_count = static_cast<i32>(ship_steps_.size()),
            }))
        {
            stop_for_fault();
            return;
        }
        for (size_t index = 0; index < ships.size(); ++index)
        {
            mods::wire::ShipStep const& from = ship_steps_[index];
            physics::ShipStep&          to   = ships[index];
            to.spin         = f64vec3{from.spin_x, from.spin_y, from.spin_z};
            to.acceleration = f64vec3{from.acceleration_x, from.acceleration_y, from.acceleration_z};
            to.throttle     = from.throttle;
            to.boost        = from.boost;
            to.assist       = from.assist;
        }
    }
}
