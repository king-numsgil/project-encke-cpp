#pragma once

#include "config/physics.hpp"
#include "config/render.hpp"
#include "config/terrain.hpp"

namespace encke::config
{
    // `text` into `out`, every key there and no other. False, logged with
    // `source`, if it is not.
    bool read_json(Render& out, string_view text, string_view source);
    bool read_json(Terrain& out, string_view text, string_view source);
    bool read_json(Physics& out, string_view text, string_view source);
}
