#pragma once

// The physics' capacities. Values to tune are in assets/config/physics.json.
namespace encke::config
{
    // Bodies, pairs of them and contacts, at most, in the world's space, and
    // bodies in a ship's.
    inline constexpr u32 kMaxBodies     = 65'536;
    inline constexpr u32 kMaxBodyPairs  = 65'536;
    inline constexpr u32 kMaxContacts   = 16'384;
    inline constexpr u32 kShipMaxBodies = 4'096;

    // Jolt's scratch memory for a step.
    inline constexpr u32 kPhysicsTempBytes = 16u << 20;
}
