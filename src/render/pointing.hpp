#pragma once

#include "render/camera.hpp"

namespace encke
{
    struct WorldTransform;

    // Pointing at the ship's displays: a ray from the eye, the display it meets
    // and where on it.
    struct Ray
    {
        f64vec3 origin{0.0};
        f64vec3 direction{0.0, 0.0, -1.0};   // unit
    };

    // From a camera through a place in its picture: x right and y down, 0 to 1,
    // of a picture `aspect` times as wide as high. The middle is where it looks.
    Ray ray_through(WorldTransform const& camera, Camera const& lens, f64vec2 const& at, f64 aspect);

    struct Pointed
    {
        u32     display = 0;     // among Scene::displays
        f32vec2 at{0.0f};        // its UVs
    };

    // The nearest display along `ray` that can be touched (InstrumentScreen::touch)
    // and has power, from its front. Nothing else is in the way: a stick or an
    // arm before a panel does not stop a finger.
    optional<Pointed> point_at(entt::registry const& registry, Ray const& ray);
}
