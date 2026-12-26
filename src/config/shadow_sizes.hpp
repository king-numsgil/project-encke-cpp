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

    // At most this many ships, nearest the camera first, have a map of the
    // sun's to themselves. The rest are in the cascades. 64 MB each.
    inline constexpr u32 kMaxShadowedShips     = 2;
    inline constexpr u32 kShipShadowResolution = 4096;

    // The maps in order: the cascades, the planet's, the ships', then the spots.
    inline constexpr u32 kPlanetShadowView = kCascadeCount;
    inline constexpr u32 kFirstShipView    = kPlanetShadowView + 1;
    inline constexpr u32 kFirstSpotView    = kFirstShipView + kMaxShadowedShips;
    inline constexpr u32 kShadowViewCount  = kFirstSpotView + kMaxShadowedSpots;

    constexpr u32 shadow_resolution(u32 view)
    {
        return view < kCascadeCount        ? kCascadeResolution
               : view == kPlanetShadowView ? kPlanetShadowResolution
               : view < kFirstSpotView     ? kShipShadowResolution
                                           : kSpotShadowResolution;
    }
}
