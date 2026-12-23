#pragma once

#include "config/physics.hpp"
#include "config/render.hpp"
#include "config/terrain.hpp"

#include <filesystem>

namespace encke::config
{
    // Reads render.json, terrain.json and physics.json from `directory`, for
    // render(), terrain() and physics() to return from then on. Once, before
    // anything that asks for them. False, with every problem logged and
    // nothing kept, if one is missing, does not read, lacks a key, has one
    // the struct does not, or holds a value the engine cannot run on.
    bool load(std::filesystem::path const& directory);

    // One file's text, `source` naming it in the log. Nullopt as above.
    optional<Render>  parse_render(string_view text, string_view source);
    optional<Terrain> parse_terrain(string_view text, string_view source);
    optional<Physics> parse_physics(string_view text, string_view source);
}
