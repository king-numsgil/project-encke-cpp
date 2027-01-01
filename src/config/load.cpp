#include "core/pch.hpp"

#include "config/load.hpp"

#include "config/config_json.hpp"
#include "core/log.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace encke::config
{
    namespace
    {
        struct Loaded
        {
            Render  render;
            Terrain terrain;
            Physics physics;
        };

        optional<Loaded> g_loaded;

        // Asked for before load(): a mistake in the program, not in a file.
        Loaded const& loaded()
        {
            if (!g_loaded.has_value())
            {
                log::error("config: read before config::load()");
                std::abort();
            }
            return *g_loaded;
        }

        // Collects what is wrong with one file's values.
        struct Check
        {
            string_view source;
            bool        ok = true;

            void that(bool holds, char const* what)
            {
                if (!holds)
                {
                    log::error("%.*s: %s", static_cast<int>(source.size()), source.data(), what);
                    ok = false;
                }
            }
        };

        optional<string> read_file(std::filesystem::path const& path)
        {
            std::ifstream file{path, std::ios::binary};
            if (!file)
            {
                log::error("config: cannot open %s", path.string().c_str());
                return nullopt;
            }
            std::ostringstream text;
            text << file.rdbuf();
            return text.str();
        }

        template<class T>
        optional<T> load_file(std::filesystem::path const& path, optional<T> (*parse)(string_view, string_view))
        {
            optional<string> const text = read_file(path);
            return text.has_value() ? parse(*text, path.string()) : nullopt;
        }
    }

    // What would divide by zero, take a log of nothing or never step. Taste is
    // the file's own business.
    optional<Render> parse_render(string_view text, string_view source)
    {
        Render render{};
        if (!read_json(render, text, source))
        {
            return nullopt;
        }
        Check check{.source = source};
        check.that(render.clusters.near > 0.0f && render.clusters.far > render.clusters.near,
                   "clusters want 0 < near < far");
        check.that(render.seat.zoom_seconds > 0.0, "seat.zoom_seconds must be over 0");
        check.that(render.shadows.distance > 0.0f, "shadows.distance must be over 0");
        check.that(render.shadows.spot_near > 0.0, "shadows.spot_near must be over 0");
        check.that(render.planetshine.fade_high > render.planetshine.fade_low,
                   "planetshine wants fade_low < fade_high");
        check.that(render.planetshine.shadow_blur > 0.0 && render.planetshine.shadow_reach > 0.0,
                   "planetshine.shadow_blur and shadow_reach must be over 0");
        check.that(render.stars.radius > 0.0f, "stars.radius must be over 0");
        check.that(render.taa.jitter_count > 0, "taa.jitter_count must be over 0");
        check.that(render.exposure.log_range > 0.0f, "exposure.log_range must be over 0");
        return check.ok ? optional<Render>{render} : nullopt;
    }

    optional<Terrain> parse_terrain(string_view text, string_view source)
    {
        Terrain terrain{};
        if (!read_json(terrain, text, source))
        {
            return nullopt;
        }
        Check check{.source = source};
        check.that(terrain.split_factor > 0.0, "split_factor must be over 0");
        check.that(terrain.cull_factor > 0.0, "cull_factor must be over 0");
        check.that(terrain.impostor_hysteresis >= 1.0, "impostor_hysteresis must be 1 or over");
        return check.ok ? optional<Terrain>{terrain} : nullopt;
    }

    optional<Physics> parse_physics(string_view text, string_view source)
    {
        Physics physics{};
        if (!read_json(physics, text, source))
        {
            return nullopt;
        }
        Physics::Character const& character = physics.character;

        Check check{.source = source};
        check.that(physics.step_hz > 0.0, "step_hz must be over 0");
        check.that(physics.max_steps > 0, "max_steps must be over 0");
        check.that(character.radius > 0.0 && character.height > 2.0 * character.radius,
                   "character wants a radius over 0 and a height over twice it");
        check.that(character.mass > 0.0, "character.mass must be over 0");
        check.that(physics.flight.max_speed > 0.0, "flight.max_speed must be over 0");
        check.that(physics.cube.size > 0.0, "cube.size must be over 0");
        check.that(physics.cube.hysteresis >= 0.0, "cube.hysteresis must be 0 or over");
        return check.ok ? optional<Physics>{physics} : nullopt;
    }

    bool load(std::filesystem::path const& directory)
    {
        // Every file before giving up, so one run names every mistake.
        optional<Render> const  render  = load_file(directory / "render.json", parse_render);
        optional<Terrain> const terrain = load_file(directory / "terrain.json", parse_terrain);
        optional<Physics> const physics = load_file(directory / "physics.json", parse_physics);
        if (!render.has_value() || !terrain.has_value() || !physics.has_value())
        {
            return false;
        }
        g_loaded = Loaded{.render = *render, .terrain = *terrain, .physics = *physics};
        return true;
    }

    Render const& render()
    {
        return loaded().render;
    }

    Terrain const& terrain()
    {
        return loaded().terrain;
    }

    Physics const& physics()
    {
        return loaded().physics;
    }
}
