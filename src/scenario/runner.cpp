#include "core/pch.hpp"

#include "scenario/runner.hpp"

#include "core/log.hpp"

namespace encke::scenario
{
    bool Runner::load(span<std::filesystem::path const> files, optional<std::filesystem::path> const& output)
    {
        for (std::filesystem::path const& file : files)
        {
            optional<Scenario> loaded = scenario::load(file);
            if (!loaded.has_value())
            {
                return false;
            }
            std::filesystem::path const folder = !output.has_value() ? file.parent_path() / "out" / loaded->name
                                                 : files.size() == 1 ? *output
                                                                     : *output / loaded->name;
            log::info("scenario \"%s\": %zu steps, captures to %s", loaded->name.c_str(), loaded->steps.size(),
                      folder.string().c_str());
            scenarios_.push_back(std::move(*loaded));
            outputs_.push_back(folder);
        }

        // Several share one start, so what is chosen at startup must agree,
        // and only the last may hand over to the user.
        for (size_t index = 1; index < scenarios_.size(); ++index)
        {
            Settings const& first = scenarios_.front().settings;
            Settings const& other = scenarios_[index].settings;
            if (other.srgb_ui.value_or(false) != first.srgb_ui.value_or(false) ||
                other.collision_lod != first.collision_lod || other.mods != first.mods ||
                other.scene.value_or(SceneKind::Field) != first.scene.value_or(SceneKind::Field))
            {
                log::error("scenario \"%s\": scene, mods, srgb_ui or collision_lod differs from \"%s\"'s; run it on its own",
                           scenarios_[index].name.c_str(), scenarios_.front().name.c_str());
                return false;
            }
        }
        for (size_t index = 0; index + 1 < scenarios_.size(); ++index)
        {
            for (Step const& step : scenarios_[index].steps)
            {
                if (std::holds_alternative<Interactive>(step))
                {
                    log::error("scenario \"%s\" hands over to the user, so it must run last",
                               scenarios_[index].name.c_str());
                    return false;
                }
            }
        }
        return true;
    }

    void Runner::start(size_t index)
    {
        index_        = index;
        running_      = true;
        step_index_   = 0;
        step_frames_  = 0;
        step_started_ = false;
        failed_       = false;
        log::info("scenario \"%s\" (%zu of %zu)", current().name.c_str(), index + 1, scenarios_.size());
    }

    Runner::Tick Runner::tick(function<StepResult(Step const&)> const& run)
    {
        while (!out_of_steps())
        {
            if (!step_started_)
            {
                step_started_ = true;
                step_frames_  = 0;
                log::info("scenario: step %zu: %s", step_index_, to_json(step()).c_str());
            }

            if (std::holds_alternative<Interactive>(step()))
            {
                log::info("scenario: handing over to the user");
                running_ = false;
                return Tick::HandedOver;
            }

            switch (run(step()))
            {
            case StepResult::Running:
                return Tick::Waiting;
            case StepResult::Done:
                end_step();
                break;
            case StepResult::Failed:
                fail();
                break;
            }
        }
        return Tick::Finished;
    }

    void Runner::end_step()
    {
        ++step_index_;
        step_started_ = false;
    }

    void Runner::fail()
    {
        failed_     = true;
        step_index_ = current().steps.size();
    }

    void Runner::count_frame()
    {
        ++step_frames_;
    }

    bool Runner::finish()
    {
        if (failed_)
        {
            log::error("scenario \"%s\" failed", current().name.c_str());
            failures_.push_back(current().name);
        }
        return index_ + 1 < scenarios_.size();
    }

    bool Runner::report_failures() const
    {
        if (failures_.empty())
        {
            return false;
        }
        string names;
        for (string const& name : failures_)
        {
            names += (names.empty() ? "" : ", ") + name;
        }
        log::error("%zu of %zu scenarios failed: %s", failures_.size(), scenarios_.size(), names.c_str());
        return true;
    }
}
