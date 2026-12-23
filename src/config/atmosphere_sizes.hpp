#pragma once

// The atmosphere's lookup tables.
namespace encke::config
{
    // Hillaire's LUT sizes: transmittance by zenith (u) and altitude (v), and
    // multiple scattering by sun zenith and altitude, square.
    inline constexpr u32 kTransmittanceLutWidth  = 256;
    inline constexpr u32 kTransmittanceLutHeight = 64;
    inline constexpr u32 kMultiscatterLutSize    = 32;

    // The sky as seen from the camera, rebuilt every frame while it is inside
    // the atmosphere: azimuth from the sun (u) by zenith angle (v), the
    // horizon given most of the rows.
    inline constexpr u32 kSkyViewLutWidth  = 192;
    inline constexpr u32 kSkyViewLutHeight = 108;
}
