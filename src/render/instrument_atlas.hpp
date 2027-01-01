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

    // Room for the dome, four rows of displays, three of which the Vera Rubin's
    // eight fill and one of which is her control panels', one of small panels, and
    // one for a large screen, her commons' wall.
    inline constexpr u32 kAtlasWidth  = 2048;
    inline constexpr u32 kAtlasHeight = 4352;

    inline constexpr VkFormat kAtlasFormat = VK_FORMAT_R8G8B8A8_SRGB;

    // 120 by 60 degrees, so texels are square in angle.
    inline constexpr Region kDome{0, 0, 2048, 1024};

    // Every display is this high, whatever it measures, but one lower than
    // kSmallPanel metres, such as an armrest's switches, which has half, and one
    // higher than kLargeScreen, which people stand in front of, and has twice that.
    inline constexpr u32 kDisplayTexels = 512;
    inline constexpr u32 kPanelTexels   = 256;
    inline constexpr u32 kScreenTexels  = 1024;
    inline constexpr f32 kSmallPanel    = 0.1f;
    inline constexpr f32 kLargeScreen   = 0.75f;

    inline constexpr u32 texels_of(f32 height)
    {
        return height < kSmallPanel ? kPanelTexels : height > kLargeScreen ? kScreenTexels : kDisplayTexels;
    }

    // Regions for displays of `sizes`, metres across and up: in rows under the
    // dome, in order, each row of one height. Nullopt for each there is no room
    // for.
    inline vector<optional<Region>> lay_out(span<f32vec2 const> sizes)
    {
        vector<optional<Region>> regions;
        u32                      x   = 0;
        u32                      y   = kDome.height;
        u32                      row = 0;   // its height, once something is in it
        for (f32vec2 const& size : sizes)
        {
            u32 const texels = texels_of(size.y);

            // In f32 until it is known to fit: a sliver of a display could be
            // wider than any u32.
            f32 const across = std::round(static_cast<f32>(texels) * size.x / size.y);
            if (!(across <= static_cast<f32>(kAtlasWidth)))
            {
                regions.push_back(nullopt);
                continue;
            }
            u32 const width = std::max(static_cast<u32>(across), 1u);
            bool const next = x + width > kAtlasWidth || (row != 0 && row != texels);
            u32 const  top  = next ? y + row : y;
            if (top + texels > kAtlasHeight)
            {
                regions.push_back(nullopt);
                continue;
            }
            regions.push_back(Region{next ? 0 : x, top, width, texels});
            x   = (next ? 0 : x) + width;
            y   = top;
            row = texels;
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
