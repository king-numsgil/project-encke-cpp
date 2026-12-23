#pragma once

#include "scenario/scenario.hpp"

namespace encke::scenario
{
    // The file as its types have it, before scenario.cpp checks what they
    // cannot say. Nullopt, logged with `source`, if it is not one.
    optional<Scenario> read_json(string_view text, string_view source);
}
