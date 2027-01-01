// The ship's instruments and their displays' pages, for ui/paint. Each instance is a
// rectangle, and what of each pixel its shape covers is worked out here, so that edges
// and curves are smooth at any size and there are no triangles to a circle.
//
// Coverage is the part of a pixel-wide square that is inside, not a distance: a line
// thinner than a pixel is as faint as it is thin, and two boxes side by side leave no
// seam where their edge is on a texel.
//
// Colours are authored in sRGB and written linear: the target is _SRGB, and blending is in
// linear space.

import lib.bindless;
import lib.colour;

// As encke::paint::Kind, ui/paint/painter.hpp.
static const uint kBox     = 0;
static const uint kOutline = 1;
static const uint kRing    = 2;
static const uint kArc     = 3;
static const uint kArrow   = 4;
static const uint kLetter  = 5;

static const float2 kCorners[6] = {
    float2(-1.0f, -1.0f), float2(1.0f, -1.0f), float2(1.0f, 1.0f),
    float2(-1.0f, -1.0f), float2(1.0f, 1.0f), float2(-1.0f, 1.0f),
};

// encke::paint::Shape, one an instance.
struct ShapeIn
{
    float2 middle  : MIDDLE;
    float2 across  : ACROSS;
    float2 up      : UP;
    float2 reach   : REACH;    // `half` there, which is a type here
    float4 numbers : NUMBERS;
    float4 colour  : COLOR;
    uint  kind    : KIND;
};

struct ShapeOut
{
    float4 position : SV_Position;
    float2 at       : PLACE;   // from the shape's middle, in its own units
    nointerpolation float2 reach   : REACH;
    nointerpolation float4 numbers : NUMBERS;
    nointerpolation float4 colour  : COLOR;
    nointerpolation uint   kind    : KIND;
};

[shader("vertex")]
ShapeOut vertex_main(ShapeIn shape, uint vertex : SV_VulkanVertexID)
{
    // A texel of room all round, for the edge to fade in.
    float2 room = 1.0f / max(float2(length(shape.across), length(shape.up)), 1e-3f);
    float2 at   = kCorners[vertex] * (shape.reach + room);
    float2 on   = shape.middle + shape.across * at.x + shape.up * at.y;

    ShapeOut output;
    output.position = float4(on * push.ui_transform.xy + push.ui_transform.zw, 0.0f, 1.0f);
    output.at       = at;
    output.reach    = shape.reach;
    output.numbers  = shape.numbers;
    output.colour   = float4(srgb_to_linear(shape.colour.rgb), shape.colour.a);
    output.kind     = shape.kind;
    return output;
}

// How much of a stretch `wide` about `at` lies between `low` and `high`.
float within(float at, float wide, float low, float high)
{
    return clamp(min(at + 0.5f * wide, high) - max(at - 0.5f * wide, low), 0.0f, wide) / wide;
}

float box(float2 at, float2 pixel, float2 reach)
{
    return within(at.x, pixel.x, -reach.x, reach.x) * within(at.y, pixel.y, -reach.y, reach.y);
}

float ring(float2 at, float2 pixel, float inner, float outer)
{
    float  away  = length(at);
    float2 way   = away > 1e-4f ? at / away : float2(1.0f, 0.0f);
    float  wide  = length(way * pixel);
    // A disc has no inner edge, not even one of no radius.
    return within(away, wide, inner > 0.01f ? inner : -2.0f * outer, outer);
}

// The part of a pixel on the inner side of an edge, `off` past which it is along `normal`,
// of unit length.
float inside(float off, float2 normal, float2 pixel)
{
    return saturate(0.5f - off / max(length(normal * pixel), 1e-4f));
}

// The font's image between its texels. Worked out here and not by a sampler, from the
// place in the letter alone: where in the image a letter happens to lie then cannot
// change how it looks, not by a rounding.
float letter(float2 at, float2 reach, float2 corner)
{
    Texture2D<float4> image = g_textures[NonUniformResourceIndex(push.ui_texture)];

    int2   size = int2(round(2.0f * reach));
    float2 on   = float2(at.x, -at.y) + reach - 0.5f;
    int2   low  = int2(floor(on));
    float2 part = on - float2(low);
    float  sum  = 0.0f;
    for (int y = 0; y < 2; ++y)
    {
        for (int x = 0; x < 2; ++x)
        {
            int2 texel = low + int2(x, y);
            if (all(texel >= 0) && all(texel < size))
            {
                float2 share = lerp(1.0f - part, part, float2(float(x), float(y)));
                sum += share.x * share.y * image.Load(int3(int2(corner) + texel, 0)).r;
            }
        }
    }
    return sum;
}

[shader("fragment")]
float4 fragment_main(ShapeOut input) : SV_Target
{
    float2 at    = input.at;
    float2 reach = input.reach;

    // How much of its own units a pixel spans. `at` is linear over the rectangle, so
    // this is the same everywhere in it.
    float2 pixel = max(float2(length(float2(ddx(at.x), ddy(at.x))), length(float2(ddx(at.y), ddy(at.y)))), 1e-4f);

    float cover = 0.0f;
    switch (input.kind)
    {
    case kBox:
        cover = box(at, pixel, reach);
        break;
    case kOutline:
        cover = box(at, pixel, reach) - box(at, pixel, max(reach - input.numbers.x, 0.0f));
        break;
    case kRing:
        cover = ring(at, pixel, input.numbers.x, input.numbers.y);
        break;
    case kArc:
    {
        // Its end, mirrored to one side: outside is past the ray that runs there.
        float2 normal = float2(input.numbers.w, -input.numbers.z);
        cover = ring(at, pixel, input.numbers.x, input.numbers.y) *
                inside(dot(float2(abs(at.x), at.y), normal), normal, pixel);
        break;
    }
    case kArrow:
    {
        float2 side   = normalize(float2(2.0f * reach.y, reach.x));
        float2 corner = float2(reach.x, -reach.y);
        cover = inside(dot(float2(abs(at.x), at.y) - corner, side), side, pixel) *
                inside(-reach.y - at.y, float2(0.0f, -1.0f), pixel);
        break;
    }
    case kLetter:
        cover = letter(at, reach, input.numbers.xy);
        break;
    default:
        break;
    }
    return float4(input.colour.rgb, input.colour.a * saturate(cover));
}
