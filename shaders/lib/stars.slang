// A sky of made-up stars, worked out from the direction a pixel looks in: no
// texture, no list. The sky is a cube of cells, each of which holds one star or
// none, whose place, brightness and colour are hashed from the cell's number.
//
// Drawn after the display curve, in display values, so a star is as bright
// whatever the exposure, and gone where the sky itself is bright.

module stars;

import lib.gpu_types;
import lib.screen;

// Along one edge of a face of the cube: 1.4 degrees a cell, some 25 pixels.
static const uint kCells = 64u;

// A star keeps this far from its cell's edges, in cells, so that a pixel looks in
// its own cell alone.
static const float kMargin = 0.15f;

// PCG, Jarzynski and Olano's pcg3d: three numbers from three.
uint3 scramble(uint3 v)
{
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    return v;
}

float3 unit(uint3 v)
{
    return float3(v >> 8u) / 16777216.0f;
}

// A place on the cube to a direction, and back: `face` is the axis, 0 to 2, and 3
// more for its negative side.
float3 from_face(uint face, float2 at)
{
    float side = face < 3u ? 1.0f : -1.0f;
    switch (face % 3u)
    {
    case 0:  return float3(side, at.x, at.y);
    case 1:  return float3(at.x, side, at.y);
    default: return float3(at.x, at.y, side);
    }
}

float2 to_face(float3 direction, out uint face)
{
    float3 size = abs(direction);
    if (size.x >= size.y && size.x >= size.z)
    {
        face = direction.x > 0.0f ? 0u : 3u;
        return direction.yz / size.x;
    }
    if (size.y >= size.z)
    {
        face = direction.y > 0.0f ? 1u : 4u;
        return direction.xz / size.y;
    }
    face = direction.z > 0.0f ? 2u : 5u;
    return direction.xy / size.z;
}

// Orange through white to blue, linear, about equally bright.
float3 tint(float t)
{
    float3 cool = float3(1.25f, 0.95f, 0.65f);
    float3 hot  = float3(0.80f, 0.98f, 1.35f);
    return lerp(cool, hot, t);
}

// What the stars add to a pixel, linear display values. `fragment` is its centre
// and `view` a direction through that, view space.
public float3 stars_at(float2 fragment, float3 view, GpuFrame frame)
{
    float3 direction = mul(frame.view_to_world, float4(view, 0.0f)).xyz;
    uint   face;
    float2 at   = to_face(direction, face);
    uint2  cell = min(uint2((at * 0.5f + 0.5f) * float(kCells)), kCells - 1u);

    uint3  seed  = scramble(uint3(cell, face));
    float3 place = unit(seed);
    float3 kind  = unit(scramble(seed));

    float2 within = (float2(cell) + lerp(kMargin, 1.0f - kMargin, place.xy)) / float(kCells);
    float3 star   = normalize(from_face(face, within * 2.0f - 1.0f));

    // Cells toward the cube's corners cover less of the sky, so fewer of them have
    // one. More do along a band, for a galaxy seen from within it.
    float2 centre  = within * 2.0f - 1.0f;
    float  covers  = pow(1.0f + dot(centre, centre), -1.5f);
    float  off     = dot(star, normalize(float3(0.36f, 0.48f, 0.80f))) / 0.22f;
    float  density = frame.stars.y * covers * (0.6f + 1.8f * exp(-off * off));
    if (place.z >= density)
    {
        return 0.0f;
    }

    // Where it is on the screen, so that it is round there and as large anywhere.
    float3 seen = mul(star, float3x3(frame.view_to_world[0].xyz, frame.view_to_world[1].xyz,
                                     frame.view_to_world[2].xyz));
    if (seen.z >= 0.0f)
    {
        return 0.0f;
    }
    float2 ndc  = float2(seen.x * frame.projection[0][0], seen.y * frame.projection[1][1]) / -seen.z;
    float2 away = (ndc_to_uv(ndc) * frame.screen.xy - fragment) / frame.stars.z;

    // As stars go, four times as many for each magnitude and a half fainter.
    float brightness = min(pow(max(kind.x, 1.0e-4f), -2.0f / 3.0f), 40.0f);
    return frame.stars.x * brightness * exp(-0.5f * dot(away, away)) * tint(kind.y);
}
