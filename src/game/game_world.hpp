#pragma once

namespace encke
{
    class AssetManager;
    class Scene;

    namespace mods
    {
        class ModHost;
    }

    // Has the mods begin a game (ModHost::start_sim) in what they know as
    // `name`, and puts all they add into `scene`, which is between begin_game()
    // and finish_game(). False if one threw.
    bool fill_scene(Scene& scene, AssetManager& assets, mods::ModHost const& mods, string_view name);
}
