#pragma once

namespace encke
{
    // The scenes there are to build, chosen at startup.
    enum class SceneKind : u32
    {
        Field = 0,   // build_test_planet: the terrain, on foot
        Space = 1,   // build_space: the ship over a plain Earth, in its seat
    };
}
