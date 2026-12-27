#pragma once

#include <algorithm>
#include <cmath>
#include <span>

// Where each of the ship's instruments is drawn in the one image they share
// (ui/instruments draws it, the renderer shows it): the dome's overlay, in the
// dome's own angular UVs, and under it the displays, each in its own
// proportions. Texels.

namespace encke::instruments
{
    struct Region
    {
        u32 x      = 0;
        u32 y      = 0;
        u32 width  = 0;
        u32 height = 0;

        bool operator==(Region const&) const = default;
    };

    // Room for the dome and three rows of displays, which the Vera Rubin's
    // eight fill.
    inline constexpr u32 kAtlasWidth  = 2048;
    inline constexpr u32 kAtlasHeight = 2560;

    inline constexpr VkFormat kAtlasFormat = VK_FORMAT_R8G8B8A8_SRGB;

    // 120 by 60 degrees, so texels are square in angle.
    inline constexpr Region kDome{0, 0, 2048, 1024};

    // Every display is this high, whatever it measures.
    inline constexpr u32 kDisplayTexels = 512;

    // Regions for displays of `sizes`, metres across and up: in rows under the
    // dome, in order. Nullopt for each there is no room for.
    inline vector<optional<Region>> lay_out(span<f32vec2 const> sizes)
    {
        vector<optional<Region>> regions;
        u32                      x = 0;
        u32                      y = kDome.height;
        for (f32vec2 const& size : sizes)
        {
            // In f32 until it is known to fit: a sliver of a display could be
            // wider than any u32.
            f32 const across = std::round(static_cast<f32>(kDisplayTexels) * size.x / size.y);
            if (!(across <= static_cast<f32>(kAtlasWidth)))
            {
                regions.push_back(nullopt);
                continue;
            }
            u32 const width = std::max(static_cast<u32>(across), 1u);
            if (x + width > kAtlasWidth)
            {
                x = 0;
                y += kDisplayTexels;
            }
            if (y + kDisplayTexels > kAtlasHeight)
            {
                regions.push_back(nullopt);
                continue;
            }
            regions.push_back(Region{x, y, width, kDisplayTexels});
            x += width;
        }
        return regions;
    }

    // As UVs of the image: xy the top left, zw the size.
    inline f32vec4 uv_region(Region const& region)
    {
        constexpr f32 kU = 1.0f / static_cast<f32>(kAtlasWidth);
        constexpr f32 kV = 1.0f / static_cast<f32>(kAtlasHeight);
        return f32vec4{static_cast<f32>(region.x) * kU, static_cast<f32>(region.y) * kV,
                       static_cast<f32>(region.width) * kU, static_cast<f32>(region.height) * kV};
    }
}
