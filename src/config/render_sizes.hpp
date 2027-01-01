#pragma once

// The renderer's capacities: what buffers and images are made from. Shaders
// read the counts they need from the Frame buffer, so nothing here is
// duplicated on the Slang side. Values to tune are in assets/config/render.json.
namespace encke::config
{
    // How many frames the CPU may be ahead of the GPU: whatever the CPU
    // rewrites every frame has a copy for each.
    inline constexpr u32 kFramesInFlight = 2;

    // Per-frame upload buffers are sized from these; anything past them is
    // dropped from the frame, not an error.
    inline constexpr u32 kMaxObjects = 4096;
    inline constexpr u32 kMaxLights  = 1024;
    inline constexpr u32 kMaxPlumes  = 64;

    // Debug lines a frame draws, 32 bytes each in a host-mapped buffer per
    // frame in flight. A few dozen LOD 1 collision chunks, triangle by
    // triangle, take a few hundred thousand.
    inline constexpr u32 kMaxDebugLines = 1u << 19;

    // Light clusters: 16x9 tiles match a 16:9 screen.
    inline constexpr u32 kClustersX           = 16;
    inline constexpr u32 kClustersY           = 9;
    inline constexpr u32 kClustersZ           = 24;
    inline constexpr u32 kClusterCount        = kClustersX * kClustersY * kClustersZ;
    inline constexpr u32 kMaxLightsPerCluster = 64;

    // What a view screen shows (render/components.hpp ViewScreen): the
    // scene's sensor camera through the whole pipeline a second time, into
    // targets of this size, then tonemapped by its own exposure into a
    // display image the screen samples. Fixed, so nothing is rebuilt as
    // screens come and go; the projection is widened to the screen in
    // whichever direction its shape does not fill. A view dome 120 by 60
    // degrees needs about 1.85 to 1 through a flat projection.
    inline constexpr u32 kSensorWidth  = 1920;
    inline constexpr u32 kSensorHeight = 1024;

    // The luminance histogram's bins; exposure.slang has the same number.
    inline constexpr u32 kExposureBins = 256;
}
