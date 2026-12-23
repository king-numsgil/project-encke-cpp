#pragma once

// The memory assets are streamed through and into.
namespace encke::config
{
    // Every mesh shares one vertex buffer and one index buffer of these many
    // elements: 288 MiB and 96 MiB of device memory. Nearly all of it is
    // terrain chunks, with room for the old and new chunks of a swap.
    inline constexpr u32 kGeometryVertexCapacity = 6u << 20;
    inline constexpr u32 kGeometryIndexCapacity  = 24u << 20;

    // Staging memory each frame may copy to the GPU, per frame in flight, so
    // twice this in host memory. It is the per-frame upload budget: what does
    // not fit waits for a later frame. Materials stage map by map, so the
    // floor is one map: 80 MiB takes a 4K RGBA8 map (64 MiB) with room over.
    // A single texture or mesh bigger than this can never be streamed.
    inline constexpr u64 kStagingBytesPerFrame = 80ull << 20;
}
