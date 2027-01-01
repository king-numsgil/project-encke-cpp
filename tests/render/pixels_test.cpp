#include "core/pch.hpp"

#include "render/pixels.hpp"

#include <catch2/catch_test_macros.hpp>

namespace encke
{
    TEST_CASE("colours are multiplied by their alpha in linear light", "[pixels]")
    {
        // Opaque, clear but coloured, and half.
        Pixels pixels{.width  = 3,
                      .height = 1,
                      .rgba   = {200, 100, 50, 255, 255, 255, 255, 0, 255, 0, 255, 128}};
        premultiply_alpha(pixels);
        CHECK(pixels.rgba == vector<u8>{200, 100, 50, 255, 0, 0, 0, 0, 188, 0, 188, 128});
    }
}
