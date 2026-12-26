// Shadow-map lookups, shared by lighting and the cascade debug view.
//
// Every map is reversed-Z like the main depth buffer: nearest the light is
// 1.0. The comparison sampler is GREATER_OR_EQUAL, so a tap returns 1 (lit)
// when the receiver is at least as near the light as the stored occluder.
//
// Maps are rendered through the same negative-height viewport as the frame, so
// clip -> UV goes through ndc_to_uv exactly like a screen-space lookup.

module shadow;

import lib.bindless;
import lib.gpu_types;
import lib.screen;

// 3x3 bilinear comparison taps, `spread` texels apart: at 1, a 4x4-texel
// footprint, smoothly weighted.
float pcf(uint image, float2 uv, float reference, float spread)
{
    Texture2D<float4>      map     = g_textures[NonUniformResourceIndex(image)];
    SamplerComparisonState compare = g_compare_samplers[NonUniformResourceIndex(push.shadow_sampler)];

    uint width;
    uint height;
    map.GetDimensions(width, height);
    float2 texel = spread / float2(width, height);

    float lit = 0.0f;
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            lit += map.SampleCmpLevelZero(compare, uv + float2(x, y) * texel, reference);
        }
    }
    return lit / 9.0f;
}

// 1 lit, 0 shadowed, for a view-space position on a surface with a view-space
// normal. The receiver is pushed along its normal by `offset_texels` of the
// map's footprint at that point, which removes acne on surfaces facing away
// from the light without the peter-panning a large depth bias would cause.
float visibility(GpuShadowView view, float3 position, float3 normal, float offset_texels, float spread = 1.0f)
{
    // Not drawn: nothing casts in it.
    if (view.params.z <= 0.0f)
    {
        return 1.0f;
    }

    float4 clip = mul(view.view_to_clip, float4(position, 1.0f));

    // A spot's texels grow with distance from the light, which clip.w is.
    float footprint = view.params.w > 0.5f ? view.params.y * clip.w : view.params.y;
    clip = mul(view.view_to_clip, float4(position + normal * footprint * offset_texels, 1.0f));

    if (clip.w <= 0.0f)
    {
        return 1.0f;
    }

    float3 ndc = clip.xyz / clip.w;
    float2 uv  = ndc_to_uv(ndc.xy);
    if (any(uv < 0.0f) || any(uv > 1.0f))
    {
        return 1.0f;
    }

    // Behind the map's box, as the ground under a ship is, a point is in the
    // shadow of anything in the map at all: over depth 0, which is empty.
    return pcf(view.image.x, uv, max(ndc.z, 0.0f), spread);
}

// Which cascade covers a view distance, or the cascade count past the last.
public uint cascade_of(float distance, GpuFrame frame)
{
    uint count = frame.counts.y;
    for (uint cascade = 0; cascade < count; ++cascade)
    {
        if (distance <= load_shadow_view(cascade).params.x)
        {
            return cascade;
        }
    }
    return count;
}

// The first cascade whose map holds a view-space position, two texels in
// from its edge for the filter, or the cascade count when none does. For a
// view other than the one the cascades were fitted to, whose depths say
// nothing about them.
public uint cascade_holding(float3 position, GpuFrame frame)
{
    uint count = frame.counts.y;
    for (uint cascade = 0; cascade < count; ++cascade)
    {
        GpuShadowView view = load_shadow_view(cascade);
        float4        clip = mul(view.view_to_clip, float4(position, 1.0f));
        float2        uv   = ndc_to_uv(clip.xy / clip.w);

        uint width;
        uint height;
        g_textures[NonUniformResourceIndex(view.image.x)].GetDimensions(width, height);
        float2 margin = 2.0f / float2(width, height);
        if (all(uv >= margin) && all(uv <= 1.0f - margin))
        {
            return cascade;
        }
    }
    return count;
}

// The nearest ships' maps, each around one ship and her alone, whatever her
// distance. Seen from far off, many of a map's texels fall in a pixel, and the taps
// spread to cover it, or the shadows would shimmer.
float ship_visibility(float3 position, float3 normal, GpuFrame frame)
{
    float pixel = -position.z * 2.0f / (frame.projection[1][1] * frame.screen.y);

    float lit = 1.0f;
    for (uint ship = 0; ship < frame.ship_shadows.y; ++ship)
    {
        GpuShadowView view   = load_shadow_view(frame.ship_shadows.x + ship);
        float         spread = max(0.5f * pixel / view.params.y, 1.0f);
        lit *= visibility(view, position, normal, frame.shadow.z * spread, spread);
    }
    return lit;
}

// Those ships are in no cascade, and nothing else is in their maps, so what the
// sun lights is what neither puts in the shade.
public float sun_visibility(float3 position, float3 normal, GpuFrame frame)
{
    float ships = ship_visibility(position, normal, frame);
    if (ships <= 0.0f)
    {
        return 0.0f;
    }

    float distance = -position.z;
    uint  cascade  = frame.shadow.w > 0.5f ? cascade_holding(position, frame) : cascade_of(distance, frame);
    if (cascade >= frame.counts.y)
    {
        return ships;
    }

    float lit  = visibility(load_shadow_view(cascade), position, normal, frame.shadow.z);
    float fade = saturate((distance - frame.shadow.y) / max(frame.shadow.x - frame.shadow.y, 1e-3f));
    return ships * lerp(lit, 1.0f, fade);
}

static const uint kPlanetTaps = 16u;

// How much of the planet a point on a surface sees, 0 to 1, out of its one map.
//
// Each tap stands for a ray toward one part of the planet's disc, and counts by
// how squarely the surface faces that ray. Rays under the surface's own horizon
// do not count, so the outside of a hull's flank looks out past the hull, and
// the inside of the same wall looks only at what is over the hull's floor. The
// tap is raised toward the planet just as far as it takes to clear the
// surface's own plane, up to the length of the ray.
//
// `noise`, 0 to 1, turns the taps, for TAA to average.
public float planet_visibility(float3 position, float3 normal, float noise, GpuFrame frame)
{
    if (frame.counts.w == kNoShadow)
    {
        return 1.0f;
    }

    GpuShadowView          view    = load_shadow_view(frame.counts.w);
    Texture2D<float4>      map     = g_textures[NonUniformResourceIndex(view.image.x)];
    SamplerComparisonState compare = g_compare_samplers[NonUniformResourceIndex(push.shadow_sampler)];

    float3 axis    = frame.planet_direction.xyz;
    float3 side    = normalize(abs(axis.y) < 0.9f ? cross(axis, float3(0.0f, 1.0f, 0.0f))
                                                  : cross(axis, float3(1.0f, 0.0f, 0.0f)));
    float3 other   = cross(side, axis);
    float  blur    = frame.planet_shadow.x;
    float  reach   = frame.planet_shadow.y;
    float  texel   = view.params.y;
    float  n_dot_a = dot(normal, axis);
    float3 origin  = position + (normal * frame.shadow.z + axis) * texel;

    float seen  = 0.0f;
    float total = 0.0f;
    for (uint i = 0; i < kPlanetTaps; ++i)
    {
        // Vogel's spiral, which covers a disc evenly.
        float  radius = blur * sqrt((float(i) + 0.5f) / float(kPlanetTaps));
        float  angle  = float(i) * 2.39996323f + noise * 6.28318531f;
        float3 across = (side * cos(angle) + other * sin(angle)) * radius;

        float over   = dot(normal, across);
        float weight = (n_dot_a * reach + over) / sqrt(reach * reach + radius * radius);
        if (weight <= 0.0f)
        {
            continue;
        }

        float  raise = n_dot_a > 1e-3f ? clamp(-over / n_dot_a, 0.0f, reach) : 0.0f;
        float4 clip  = mul(view.view_to_clip, float4(origin + across + axis * raise, 1.0f));
        seen  += weight * map.SampleCmpLevelZero(compare, ndc_to_uv(clip.xy), clip.z);
        total += weight;
    }
    return total > 0.0f ? seen / total : 0.0f;
}

public float spot_visibility(uint index, float3 position, float3 normal, GpuFrame frame)
{
    GpuShadowView view = load_shadow_view(index);
    float         lit  = visibility(view, position, normal, frame.shadow.z);
    return lerp(1.0f, lit, view.params.z);
}
