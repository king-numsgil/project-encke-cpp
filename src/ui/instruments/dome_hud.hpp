#pragma once

#include "render/instrument_atlas.hpp"
#include "ui/instruments/flight_data.hpp"

struct ImDrawList;

namespace encke::instruments
{
    // What the dome shows over the sensor's view, into `region`: tapes of the
    // bow's heading and elevation among the stars, the throttle and speed,
    // and arrows to the heading's markers while they are off the dome. The
    // markers themselves and the crosshair are the shader's (lib/hud),
    // sharper than an image.
    void dome_hud(ImDrawList& list, Region const& region, Readings const& readings);
}
