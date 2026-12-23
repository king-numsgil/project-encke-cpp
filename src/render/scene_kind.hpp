#pragma once

namespace encke
{
    // The scenes there are to build, chosen at startup.
    enum class SceneKind : u32
    {
        Field = 0,   // build_test_planet: the terrain, on foot
        Space = 1,   // build_space: what the game puts there, in a ship's seat
    };

    // As --scene and the mods have it.
    constexpr string_view name(SceneKind scene)
    {
        return scene == SceneKind::Space ? "space" : "field";
    }
}
