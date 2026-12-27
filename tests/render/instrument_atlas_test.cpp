#include "core/pch.hpp"

#include "render/instrument_atlas.hpp"

#include <limits>

#include <catch2/catch_test_macros.hpp>

namespace encke::instruments
{
    TEST_CASE("the Vera Rubin's displays all fit, apart, in their own proportions", "[instruments]")
    {
        // The two front seats' three, one at each rear seat, and the front
        // seats' armrests.
        f32vec2 const side{0.19f, 0.2f};
        f32vec2 const centre{0.3f, 0.2f};
        f32vec2 const rear{0.24f, 0.16f};
        f32vec2 const armrest{0.074f, 0.058f};
        array<f32vec2, 12> const sizes{
            {side, centre, side, side, centre, side, rear, rear, armrest, armrest, armrest, armrest}};

        vector<optional<Region>> const regions = lay_out(sizes);
        REQUIRE(regions.size() == sizes.size());
        for (size_t index = 0; index < regions.size(); ++index)
        {
            CAPTURE(index);
            REQUIRE(regions[index].has_value());
            Region const& region = *regions[index];
            CHECK(region.x + region.width <= kAtlasWidth);
            CHECK(region.y >= kDome.y + kDome.height);
            CHECK(region.y + region.height <= kAtlasHeight);
            for (size_t other = 0; other < index; ++other)
            {
                Region const& before = *regions[other];
                bool const    apart  = before.x + before.width <= region.x || region.x + region.width <= before.x ||
                                   before.y + before.height <= region.y || region.y + region.height <= before.y;
                CHECK(apart);
            }
        }
        CHECK(regions[0]->width == 486);
        CHECK(regions[1]->width == 768);
        CHECK(regions[7]->width == 768);
        CHECK(regions[8]->width == 327);
        CHECK(regions[8]->height == kPanelTexels);
        CHECK(regions[11]->y == regions[8]->y);
    }

    TEST_CASE("a display there is no room for has no region", "[instruments]")
    {
        // Twelve square ones fill it.
        vector<optional<Region>> const many = lay_out(vector<f32vec2>(14, f32vec2{0.1f, 0.1f}));
        CHECK(many[11].has_value());
        CHECK_FALSE(many[12].has_value());
        CHECK_FALSE(many[13].has_value());

        // One too wide leaves the next its place.
        vector<optional<Region>> const wide =
            lay_out(vector<f32vec2>{f32vec2{9.0f, 1.0f}, f32vec2{1.0f, std::numeric_limits<f32>::min()}, f32vec2{1.0f}});
        CHECK_FALSE(wide[0].has_value());
        CHECK_FALSE(wide[1].has_value());
        CHECK(wide[2] == Region{0, kDome.height, 512, 512});
    }
}
