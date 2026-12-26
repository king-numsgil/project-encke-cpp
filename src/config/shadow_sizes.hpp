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

    // The planet light's one map. Coarse, since its lookups are blurred wide.
    inline constexpr u32 kPlanetShadowResolution = 1024;

    // The maps in order: the cascades, the planet's, then the spots.
    inline constexpr u32 kPlanetShadowView = kCascadeCount;
    inline constexpr u32 kFirstSpotView    = kPlanetShadowView + 1;
    inline constexpr u32 kShadowViewCount  = kFirstSpotView + kMaxShadowedSpots;

    constexpr u32 shadow_resolution(u32 view)
    {
        return view < kCascadeCount        ? kCascadeResolution
               : view == kPlanetShadowView ? kPlanetShadowResolution
                                           : kSpotShadowResolution;
    }
}
