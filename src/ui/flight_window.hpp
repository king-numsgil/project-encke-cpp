#pragma once

#include "physics/ship_flight.hpp"

namespace encke
{
    // The instruments for flying a ship: debug-grade, in the overlay's lower
    // right corner. `up` and `altitude` are the nearest body's at the ship.
    void flight_window(physics::ShipFlight const& flight, f64vec3 const& up, f64 altitude);
}
