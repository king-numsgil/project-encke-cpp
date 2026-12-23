#pragma once

// Sizes of what the terrain bakes. Its LOD factors are in
// assets/config/terrain.json.
namespace encke::config
{
    // Each body's surface map (terrain/surface_map): a cube of this many
    // texels a face side, about 12 km at the Earth's face centres, inside a
    // border of this many, which keeps filtering and the first four mips
    // from reaching into the next face's tile.
    inline constexpr u32 kSurfaceMapFace   = 1024;
    inline constexpr u32 kSurfaceMapBorder = 16;
}
