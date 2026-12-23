#pragma once

#include <cmath>

// What the scene builders share, private to the scene_*.cpp files.
namespace encke::scene_build
{
    // Where the north pole sits in the world: a kilometre-scale offset in
    // every axis, so the scene is where f32 world coordinates would
    // already be jittering. Set to zero to compare: the rendered image
    // must not change.
    inline f64vec3 const kWorldOrigin{1'000'000.0, 250'000.0, -700'000.0};

    inline constexpr f64 kPi = 3.14159265358979323846;

    // The Sun's direction from the Earth, fixed: 12 degrees north of the
    // equator, turned kSunLongitude about the axis from +X toward +Z.
    // It stands about 20 degrees up over the field's site, low enough that
    // shadows cross every cascade.
    inline constexpr f64 kSunDeclination = 0.21;   // radians
    inline constexpr f64 kSunLongitude   = 0.6;

    inline f64vec3 sun_direction()
    {
        return f64vec3{std::cos(kSunDeclination) * std::cos(kSunLongitude),
                       std::sin(kSunDeclination),
                       std::cos(kSunDeclination) * std::sin(kSunLongitude)};
    }

    inline f32 srgb_to_linear(f32 c)
    {
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }

    inline f32vec3 srgb_to_linear(f32vec3 c)
    {
        return f32vec3{srgb_to_linear(c.r), srgb_to_linear(c.g), srgb_to_linear(c.b)};
    }
}
