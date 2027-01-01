#include "core/pch.hpp"

#include "scenario/scenario.hpp"

#include "core/log.hpp"
#include "scenario/scenario_json.hpp"

#include <fstream>
#include <sstream>

namespace encke::scenario
{
    namespace
    {
        // What the types cannot say, checked before anything runs.
        bool validate(Scenario const& scenario, string_view source)
        {
            bool ok = true;
            for (size_t index = 0; index < scenario.steps.size(); ++index)
            {
                Step const& step = scenario.steps[index];
                if (Capture const* const capture = std::get_if<Capture>(&step))
                {
                    std::filesystem::path const file{capture->file};
                    if (capture->file.empty() || file.is_absolute() || file.has_root_path())
                    {
                        log::error("%.*s: step %zu: capture wants a file name relative to the "
                                   "output folder, got \"%s\"",
                                   static_cast<int>(source.size()), source.data(), index,
                                   capture->file.c_str());
                        ok = false;
                    }
                }
                else if (Action const* const action = std::get_if<Action>(&step))
                {
                    if (action->action.empty() || action->value.empty() || action->value.size() > 3)
                    {
                        log::error("%.*s: step %zu: action wants an action's name and one to three values",
                                   static_cast<int>(source.size()), source.data(), index);
                        ok = false;
                    }
                }
                else if (PlaceModel const* const model = std::get_if<PlaceModel>(&step))
                {
                    std::filesystem::path const file{model->file};
                    if (model->file.empty() || file.is_absolute() || file.has_root_path())
                    {
                        log::error("%.*s: step %zu: model wants a glTF's path relative to assets/, got \"%s\"",
                                   static_cast<int>(source.size()), source.data(), index, model->file.c_str());
                        ok = false;
                    }
                }
                else if (PlaceLight const* const light = std::get_if<PlaceLight>(&step))
                {
                    // A shadow map is a perspective, which cannot open to a
                    // half circle.
                    if (light->position == light->target || light->angle <= 0.0 || light->angle > 80.0 ||
                        light->intensity <= 0.0f || light->radius <= 0.0f)
                    {
                        log::error("%.*s: step %zu: light wants a target away from its position, an angle over 0 "
                                   "and up to 80 degrees, and an intensity and radius over 0",
                                   static_cast<int>(source.size()), source.data(), index);
                        ok = false;
                    }
                }
                else if (ShowPage const* const shown = std::get_if<ShowPage>(&step))
                {
                    if (shown->display.empty() || shown->page.empty())
                    {
                        log::error("%.*s: step %zu: page wants a display's name and a page's",
                                   static_cast<int>(source.size()), source.data(), index);
                        ok = false;
                    }
                }
                else if (TurnKnob const* const turned = std::get_if<TurnKnob>(&step))
                {
                    if (turned->knob.empty() || turned->to.empty())
                    {
                        log::error("%.*s: step %zu: knob wants a knob's name and \"to\", a position's",
                                   static_cast<int>(source.size()), source.data(), index);
                        ok = false;
                    }
                }
                else if (Settings const* const settings = std::get_if<Settings>(&step))
                {
                    for (auto const& [name, set] : {std::pair{"scene", settings->scene.has_value()},
                                                    std::pair{"game", settings->game.has_value()},
                                                    std::pair{"mods", settings->mods.has_value()},
                                                    std::pair{"srgb_ui", settings->srgb_ui.has_value()},
                                                    std::pair{"collision_lod", settings->collision_lod.has_value()}})
                    {
                        if (set)
                        {
                            log::error("%.*s: step %zu: %s is chosen at startup; set it in \"settings\"",
                                       static_cast<int>(source.size()), source.data(), index, name);
                            ok = false;
                        }
                    }
                }
            }
            return ok;
        }
    }

    optional<Scenario> parse(string_view text, string_view source)
    {
        optional<Scenario> scenario = read_json(text, source);
        if (!scenario.has_value() || !validate(*scenario, source))
        {
            return nullopt;
        }
        return scenario;
    }

    optional<Scenario> load(std::filesystem::path const& path)
    {
        std::ifstream file{path, std::ios::binary};
        if (!file)
        {
            log::error("scenario: cannot open %s", path.string().c_str());
            return nullopt;
        }

        std::ostringstream text;
        text << file.rdbuf();

        optional<Scenario> scenario = parse(text.str(), path.string());
        if (scenario.has_value() && scenario->name.empty())
        {
            scenario->name = path.stem().string();
        }
        return scenario;
    }
}
