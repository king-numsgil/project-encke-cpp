#pragma once

namespace encke
{
    // How the camera gets about: on foot as a character on the ground, flying
    // free (FlyCamera), or in the pilot's seat, flying the ship (SeatCamera).
    // X toggles between the jetpack and whichever of the others the scene
    // starts in.
    enum class Movement : u32
    {
        Walk    = 0,
        Jetpack = 1,
        Seat    = 2,
    };
}
