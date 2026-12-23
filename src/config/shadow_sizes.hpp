#pragma once

// How many shadow maps there are, and their resolutions. Distances and biases
// are in assets/config/render.json.
namespace encke::config
{
    // The sun's cascades.
    inline constexpr u32 kCascadeCount      = 4;
    inline constexpr u32 kCascadeResolution = 2048;

    // At most this many shadow-casting spots are shadowed per frame, chosen
    // nearest the camera first among those in view and within their own
    // shadow range. The rest still light, unshadowed.
    inline constexpr u32 kMaxShadowedSpots     = 4;
    inline constexpr u32 kSpotShadowResolution = 1024;

    inline constexpr u32 kShadowViewCount = kCascadeCount + kMaxShadowedSpots;
}
