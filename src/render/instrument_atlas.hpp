#pragma once

// Where each of the ship's instruments is drawn in the one image they share
// (ui/instruments draws it, the renderer shows it): the dome's overlay, in the
// dome's own angular UVs, and a square a multifunction display. Texels.

namespace encke::instruments
{
    struct Region
    {
        u32 x      = 0;
        u32 y      = 0;
        u32 width  = 0;
        u32 height = 0;
    };

    // A multifunction display: the `screen` its node's glTF extras name.
    struct Mfd
    {
        string_view screen;
        Region      region;
    };

    inline constexpr u32 kAtlasWidth  = 2048;
    inline constexpr u32 kAtlasHeight = 1536;

    inline constexpr VkFormat kAtlasFormat = VK_FORMAT_R8G8B8A8_SRGB;

    // 120 by 60 degrees, so texels are square in angle.
    inline constexpr Region kDome{0, 0, 2048, 1024};

    // By slot, which InstrumentScreen and the pages (ui/instruments/pages)
    // go by.
    inline constexpr array<Mfd, 3> kMfds{{
        {"seat_left", {0, 1024, 512, 512}},
        {"seat_centre", {512, 1024, 512, 512}},
        {"seat_right", {1024, 1024, 512, 512}},
    }};

    inline optional<u32> mfd_named(string_view screen)
    {
        for (u32 slot = 0; slot < kMfds.size(); ++slot)
        {
            if (kMfds[slot].screen == screen)
            {
                return slot;
            }
        }
        return nullopt;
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
