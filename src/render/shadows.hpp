#pragma once

#include "config/shadow_sizes.hpp"
#include "render/extract.hpp"

namespace encke
{
    // One shadow map's view for this frame. World space, f64, CPU only: the
    // renderer composes these with each object's model, and with the camera's
    // inverse view for the lighting pass, before anything is narrowed.
    struct ShadowMapView
    {
        f64mat4 light_view{1.0};    // world -> light view, looking down -Z
        f64mat4 projection{1.0};    // light view -> map clip, reversed-Z

        // Cascade: half-width of the orthographic box. Spot: light range.
        f64 extent = 0.0;

        // Cascade: far view distance of the frustum slice it covers.
        f64 far_distance = 0.0;

        // Metres per texel; for a spot, per metre of distance from the light.
        f64 texel = 0.0;

        f32  strength    = 1.0f;    // fades a spot's shadow out at its range limit
        bool perspective = false;

        // Whether an object with this world bounding sphere can put anything
        // into the map. Conservative.
        bool may_cast(f64vec3 const& centre, f64 radius) const;
    };

    struct ShadowPlan
    {
        // Cascades first, nearest to farthest, then the planet's, then the
        // chosen spots.
        array<ShadowMapView, config::kShadowViewCount> views{};
        u32 cascade_count = 0;
        u32 spot_count    = 0;

        // Whether the planet's light has anything to shadow it. Its map is
        // drawn either way, empty without.
        bool planet = false;

        // Index into the frame's RenderList::lights behind spot view
        // kFirstSpotView + i.
        array<u32, config::kMaxShadowedSpots> spot_lights{};

        // Every map drawn this frame is before this one.
        u32 view_count() const { return config::kFirstSpotView + spot_count; }
    };

    // Whether an object goes in the planet's map: an outdoor model near the
    // camera. Never the ground, which is the light.
    bool casts_planet_shadow(RenderObject const& object, f64vec3 const& camera);

    // Whether a view-space sphere reaches into the camera's frustum, given
    // the projection's focal lengths, [0][0] and [1][1].
    bool sphere_in_view(f64vec3 const& centre, f64 radius, f64 focal_x, f64 focal_y);

    // Fits the sun's cascades to the camera's frustum, texel-snapped so they
    // do not shimmer as the camera moves, and picks which of `lights`, the
    // frame's extracted ones, get a map this frame.
    // `to_sun` is the direction toward the star, world space, unit. The planet's
    // map, when `planet` gives light, is fitted around what of `objects` casts in
    // it.
    void plan_shadows(CameraView const& camera, f64vec3 const& to_sun, optional<Planetlight> const& planet,
                      span<RenderObject const> objects, span<RenderLight const> lights, f64 aspect,
                      ShadowPlan& plan);
}
