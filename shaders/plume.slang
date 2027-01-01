// What engines blow out (Plume, render/components.hpp): glowing gas, added to HDR once
// everything solid is lit and behind its air. It hides nothing.
//
// A plume is two cones, one in the other, drawn from both sides: a surface seen
// edge-on fades, as the gas is thinnest there, so neither has an outline. Seen from
// behind, up the exhaust, every surface is edge-on, so a glow at the nozzle that faces
// the camera stands in for the gas looked along.
//
// Nothing is written to depth or to the motion vectors. Depth is read here instead of
// being tested, for the gas to fade out softly where it meets something.

import lib.bindless;
import lib.cluster;
import lib.gpu_types;

// Mirrored in gpu::kPlumeVertices, render/gpu_types.hpp.
static const uint kRings        = 24;
static const uint kSides        = 32;
static const uint kConeVertices = kRings * kSides * 6;

// How much wider a cone is at its end than at the nozzle.
static const float kSpread = 2.6f;

// The inner cone, next to the whole.
static const float kInnerRadius = 0.5f;
static const float kInnerLength = 0.6f;

// The glow's half width, in nozzle radii.
static const float kGlowReach = 3.0f;

// Puffs in sight at once along a plume.
static const float kPuffs = 5.0f;

// Metres over which gas fades out in front of something solid, and before the camera.
static const float kSoft = 0.6f;

// HDR is half floats, which hold 65504: what one surface adds stays well under it, for
// as many as can lie over one another.
static const float kMost = 10000.0f;

static const float2 kCorners[6] = {
    float2(0.0f, 0.0f), float2(1.0f, 0.0f), float2(1.0f, 1.0f),
    float2(0.0f, 0.0f), float2(1.0f, 1.0f), float2(0.0f, 1.0f),
};

struct PlumeOut
{
    float4 position : SV_Position;
    float3 view     : VIEW;      // view space
    float3 normal   : NORMAL;    // of a cone; zero for the glow
    float3 at       : PLACE;     // a cone's: x 0 to 1 along it, y along the whole plume. The glow's: xy -1 to 1
    nointerpolation uint plume : PLUME;
    nointerpolation uint inner : INNER;
};

GpuPlume load_plume(uint index)
{
    return g_buffers[NonUniformResourceIndex(push.plumes)].Load<GpuPlume>(index * kPlumeStride);
}

[shader("vertex")]
PlumeOut plume_vertex(uint vertex : SV_VulkanVertexID, uint instance : SV_VulkanInstanceID)
{
    GpuFrame frame  = load_frame();
    GpuPlume plume  = load_plume(instance);
    float3   nozzle = plume.position_radius.xyz;
    float    radius = plume.position_radius.w;
    float3   along  = plume.along_length.xyz;
    float2   corner = kCorners[vertex % 6u];

    PlumeOut output;
    output.plume = instance;
    output.inner = vertex / kConeVertices;

    if (vertex >= 2u * kConeVertices)
    {
        // Facing the camera, which looks down -Z.
        float2 across = corner * 2.0f - 1.0f;
        output.view   = nozzle + float3(across * kGlowReach * radius, 0.0f);
        output.normal = 0.0f;
        output.at     = float3(across, 0.0f);
    }
    else
    {
        uint  quad  = (vertex % kConeVertices) / 6u;
        float t     = (float(quad / kSides) + corner.y) / float(kRings);
        float angle = (float(quad % kSides) + corner.x) / float(kSides) * 6.28318531f;

        float3 side  = normalize(abs(along.y) < 0.9f ? cross(along, float3(0.0f, 1.0f, 0.0f))
                                                     : cross(along, float3(1.0f, 0.0f, 0.0f)));
        float3 other = cross(along, side);
        float3 away  = side * cos(angle) + other * sin(angle);

        bool  inner = output.inner == 1u;
        float reach = plume.along_length.w * (inner ? kInnerLength : 1.0f);
        float from  = radius * (inner ? kInnerRadius : 0.95f);
        float slope = from * kSpread / reach;

        output.view   = nozzle + along * (t * reach) + away * (from + slope * t * reach);
        output.normal = normalize(away - along * slope);
        output.at     = float3(t, t * reach / plume.along_length.w, 0.0f);
    }
    output.position = mul(frame.projection, float4(output.view, 1.0f));
    return output;
}

[shader("fragment")]
float4 plume_fragment(PlumeOut input) : SV_Target0
{
    GpuFrame frame = load_frame();
    GpuPlume plume = load_plume(input.plume);

    float depth    = g_textures[NonUniformResourceIndex(push.gbuffer_depth)].Load(int3(int2(input.position.xy), 0)).x;
    float distance = view_distance(input.view);
    float solid    = depth > 0.0f ? distance_from_depth(depth, frame) : 1.0e9f;
    float seen     = saturate((solid - distance) / kSoft) * saturate(distance / kSoft);

    float3 colour = plume.radiance.rgb;
    float  strength;
    if (input.inner == 2u)
    {
        // A bright heart and a wide, faint halo. Seen from the side the cones have
        // light enough, so it is for who looks up the exhaust.
        float away = dot(input.at.xy, input.at.xy);
        float up   = saturate(dot(normalize(input.view), -plume.along_length.xyz));
        strength   = (0.9f * exp(-9.0f * away) + 0.25f * exp(-3.0f * away)) * saturate(1.0f - away) *
                     lerp(0.25f, 1.0f, up);
        colour     = lerp(colour, dot(colour, 1.0f / 3.0f), 0.4f);
    }
    else
    {
        float facing = abs(dot(normalize(input.normal), normalize(input.view)));
        float fade   = pow(saturate(1.0f - input.at.x), 1.5f);
        // Down the plume, each puff narrower than the gap after it.
        float wave = 0.5f + 0.5f * cos(6.28318531f * (input.at.y * kPuffs - plume.radiance.w));
        float puff = lerp(1.0f, 0.35f + 0.95f * wave * wave, plume.puffs.x * smoothstep(0.0f, 0.12f, input.at.y));
        bool  core = input.inner == 1u;
        strength   = fade * facing * facing * puff * (core ? 1.0f : 0.45f);
        colour     = core ? lerp(colour, dot(colour, 1.0f / 3.0f), 0.55f * fade) : colour;
    }
    return float4(min(colour * strength * seen, kMost), 0.0f);
}
