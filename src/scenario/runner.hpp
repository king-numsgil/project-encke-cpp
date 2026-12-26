#pragma once

#include "scenario/scenario.hpp"

#include <filesystem>

namespace encke::scenario
{
    enum class StepResult
    {
        Running,   // continues next frame
        Done,
        Failed,
    };

    // Where a run of scenarios has got to: the files, the step at hand and
    // what failed. What a step does is the caller's.
    class Runner
    {
    public:
        // Reads every file, in the order they will run. `output` is where
        // captures go: with one scenario, the folder itself; with several,
        // <output>/<name> for each; by default out/<name> beside each file.
        // False, logged, if one does not read or they cannot share a process.
        bool load(span<std::filesystem::path const> files, optional<std::filesystem::path> const& output);

        // No file was asked for.
        bool empty() const { return scenarios_.empty(); }

        // The first one's settings, which all agree on where they are chosen
        // at startup. Not when empty().
        Settings const& startup() const { return scenarios_.front().settings; }

        // Whether one is running: from start() until it hands over to the
        // user.
        bool running() const { return running_; }

        // Makes the scenario at `index` the one running, at its first step.
        void   start(size_t index);
        size_t index() const { return index_; }

        // One in the order they run, there while index is under their number.
        Scenario const& at(size_t index) const { return scenarios_[index]; }

        Scenario const&              current() const { return scenarios_[index_]; }
        std::filesystem::path const& output() const { return outputs_[index_]; }

        // The step being run, and the frames drawn while it ran before this
        // one.
        Step const& step() const { return current().steps[step_index_]; }
        u32         step_frames() const { return step_frames_; }

        enum class Tick
        {
            Waiting,      // step() goes on next frame
            Finished,     // out of steps, or failed
            HandedOver,   // to the user; nothing is running
        };

        // Runs steps through `run` until one has to wait for a frame.
        Tick tick(function<StepResult(Step const&)> const& run);

        // The step at hand is over, for one that ends after its frame.
        void end_step();

        // The scenario has failed: no more of its steps run.
        void fail();

        bool out_of_steps() const { return step_index_ >= current().steps.size(); }

        // A frame was drawn while the step at hand waits.
        void count_frame();
        bool waiting() const { return running_ && step_started_; }

        // The current one has run out of steps: records whether it failed.
        // Returns whether there is a next.
        bool finish();

        // Logs which scenarios failed, if any; returns whether any did.
        bool report_failures() const;

    private:
        vector<Scenario>              scenarios_;
        vector<std::filesystem::path> outputs_;
        size_t                        index_ = 0;
        bool                          running_ = false;

        size_t         step_index_   = 0;
        u32            step_frames_  = 0;
        bool           step_started_ = false;
        bool           failed_       = false;
        vector<string> failures_;
    };
}
