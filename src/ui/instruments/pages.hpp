#pragma once

#include "mods/wire.generated.hpp"
#include "ui/instruments/flight_data.hpp"

namespace encke
{
    class Scene;

    namespace mods
    {
        class ModHost;
    }
}

namespace encke::instruments
{
    // What the ship's displays show this frame, by the mods: their pages as
    // commands, which Instruments paints, and what has power and glows, which
    // goes into the scene. Nothing here needs a window or a GPU.
    class Pages
    {
    public:
        // The scene's displays, for the mods whose pages they show. Their names
        // are the scene's.
        static vector<mods::wire::DisplayInfo> displays(Scene const& scene);

        enum class Result
        {
            Nothing,   // no flown ship, or its dome is still loading
            Drawn,
            Faulted,   // a page threw; ModHost::fault() has it
        };

        // Has the mods draw this frame's from the scene as last updated,
        // `seconds` after the last. `loading` is whether more of the scene's
        // models may be on their way.
        // Which displays and domes have power, how hot what glows is, where what
        // moves is and how the engines burn, by the mods, goes into the scene
        // (Scene::set_lit, set_glows, set_moves, set_plumes).
        Result update(Scene& scene, f64 seconds, mods::ModHost const& mods, bool loading);

        // As the last update() left them. The frames, one for each of the
        // scene's displays, are good until the next.
        Result                                last() const { return last_; }
        Readings const&                       readings() const { return readings_; }
        span<mods::wire::DisplayFrame const> frames() const { return frames_; }

    private:
        Result draw(Scene& scene, f64 seconds, mods::ModHost const& mods, bool loading);

        Result   last_ = Result::Nothing;
        Readings readings_;

        vector<mods::wire::DisplayFrame> frames_;

        // 1 for each display and each dome with power.
        vector<u8> displays_lit_;
        vector<u8> domes_lit_;

        // How hot each of the ship's glows is.
        vector<f32vec4> glows_;

        // Where each of its moving parts is, and how each of its plumes.
        vector<f32>     moves_;
        vector<f32vec3> plumes_;
    };
}
