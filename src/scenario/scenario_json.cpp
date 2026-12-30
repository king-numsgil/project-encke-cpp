#include "core/pch.hpp"

#include "scenario/scenario_json.hpp"

#include "core/log.hpp"

#include <glaze/glaze.hpp>

// Everything of glaze's a scenario needs, on its own because it is slow to
// compile: only a change to the file format should pay for it.

// Names as a scenario file spells them. Every enum and step is listed here,
// so a new one fails to compile until it has a name.
template<>
struct glz::meta<encke::Tonemap>
{
    using enum encke::Tonemap;
    static constexpr auto value = enumerate("aces", Aces, "agx", AgX, "neutral", PbrNeutral);
};

template<>
struct glz::meta<encke::DebugView>
{
    using enum encke::DebugView;
    static constexpr auto value = enumerate("clustered", Lit, "brute_force", BruteForce);
};

template<>
struct glz::meta<encke::DebugWindow>
{
    using enum encke::DebugWindow;
    static constexpr auto value = enumerate("cluster_heat", ClusterHeat, "normals", Normals,
                                            "motion", Motion, "cascades", Cascades);
};

template<>
struct glz::meta<encke::Wireframe>
{
    using enum encke::Wireframe;
    static constexpr auto value = enumerate("off", Off, "overlay", Overlay, "only", Only);
};

template<>
struct glz::meta<encke::Movement>
{
    using enum encke::Movement;
    static constexpr auto value = enumerate("walk", Walk, "jetpack", Jetpack, "seat", Seat);
};

template<>
struct glz::meta<encke::SceneKind>
{
    using enum encke::SceneKind;
    static constexpr auto value = enumerate("field", Field, "space", Space);
};

template<>
struct glz::meta<encke::scenario::Shape>
{
    using enum encke::scenario::Shape;
    static constexpr auto value = enumerate("box", Box, "sphere", Sphere);
};

template<>
struct glz::meta<encke::scenario::Step>
{
    static constexpr std::string_view tag = "op";
    static constexpr auto ids = std::array{"settle", "capture", "camera", "fly", "wait",
                                           "freeze_terrain", "thaw_terrain", "interactive", "set",
                                           "spawn", "walk", "action", "model", "light", "page",
                                           "knob", "look", "save", "load"};
};

namespace encke::scenario
{
    namespace
    {
        // Comments, since the files are written by hand. Unknown keys stay an
        // error: a misspelt setting would otherwise do nothing, silently.
        constexpr glz::opts kRead{.comments = true};
    }

    optional<Scenario> read_json(string_view text, string_view source)
    {
        Scenario scenario;
        // glaze reads from a null-terminated buffer.
        string const buffer{text};
        if (glz::error_ctx const error = glz::read<kRead>(scenario, buffer))
        {
            string const message = glz::format_error(error, buffer);
            log::error("%.*s: %s", static_cast<int>(source.size()), source.data(), message.c_str());
            return nullopt;
        }
        return scenario;
    }

    string to_json(Step const& step)
    {
        // Optional fields that are empty are left out.
        auto const json = glz::write_json(step);
        return json.has_value() ? *json : string{};
    }

    string_view op_name(Step const& step)
    {
        return glz::meta<Step>::ids[step.index()];
    }
}
