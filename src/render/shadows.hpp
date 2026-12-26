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

        // Orthographic: half-width of the box, and how far it reaches from the
        // light. Spot: light range, and unused.
        f64 extent = 0.0;
        f64 depth  = 0.0;

        // Cascade: far view distance of the frustum slice it covers.
        f64 far_distance = 0.0;

        // Metres per texel; for a spot, per metre of distance from the light.
        f64 texel = 0.0;

        f32  strength    = 1.0f;    // fades a spot's shadow out at its range limit
        bool perspective = false;

        // One of the sun's, all of it in the shadow of a planet: the lighting
        // pass has no sunlight there to shadow, so nothing belongs in it.
        bool sunless = false;

        // Planned, and something to draw in it, which the shadow pass finds
        // out. One that is not drawn shadows nothing, as an empty one would.
        bool drawn = false;

        // Whether an object with this world bounding sphere can put anything
        // into the map. Conservative.
        bool may_cast(f64vec3 const& centre, f64 radius) const;
    };

    struct ShadowPlan
    {
        // Cascades first, nearest to farthest, then the planet's, the chosen
        // ships', and the chosen spots.
        array<ShadowMapView, config::kShadowViewCount> views{};
        u32 cascade_count = 0;
        u32 ship_count    = 0;
        u32 spot_count    = 0;

        // Whether the planet's light has anything to shadow it.
        bool planet = false;

        // The ship alone in view kFirstShipView + i.
        array<entt::entity, config::kMaxShadowedShips> ships{};

        // Index into the frame's RenderList::lights behind spot view
        // kFirstSpotView + i.
        array<u32, config::kMaxShadowedSpots> spot_lights{};

        // Every map planned this frame is before this one.
        u32 view_count() const { return config::kFirstSpotView + spot_count; }

        // Whether an object belongs in a map, wherever it is. A ship with a map
        // of her own is in no cascade: what the sun lights looks in both.
        bool holds(u32 view, RenderObject const& object, f64vec3 const& camera) const;
    };

    // Whether an object goes in the planet's map: an outdoor model near the
    // camera. Never the ground, which is the light.
    bool casts_planet_shadow(RenderObject const& object, f64vec3 const& camera);

    // Whether a view-space sphere reaches into the camera's frustum, given
    // the projection's focal lengths, [0][0] and [1][1].
    bool sphere_in_view(f64vec3 const& centre, f64 radius, f64 focal_x, f64 focal_y);

    // Fits the sun's cascades to the camera's frustum, texel-snapped so they
    // do not shimmer as the camera moves; a map around each of the nearest
    // ships; the planet's, when it gives light, around what casts in it; and
    // picks which of the lights get a map this frame.
    void plan_shadows(RenderList const& list, f64 aspect, ShadowPlan& plan);
}
