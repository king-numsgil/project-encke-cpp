// The flying symbols on a view screen: a crosshair where the bow points, and
// where the ship is heading and where it comes from. Drawn from the direction
// each pixel of the screen shows, so they are sharp whatever the sensor's
// resolution, and stand exactly on what they mark.
//
// Directions are in the sensor's frame: +Z ahead, +Y up, +X the viewer's left.

module hud;

static const float kDegree = 0.01745329f;

// Half a line's width.
static const float kLine = 0.06f * kDegree;

static const float3 kCrosshairColour  = float3(0.55f, 0.95f, 1.0f);
static const float3 kProgradeColour   = float3(0.15f, 1.0f, 0.2f);
static const float3 kRetrogradeColour = float3(1.0f, 0.35f, 0.05f);

// Where `d` lies about `centre`, x to the viewer's right and y up, in
// radians near it. False behind it.
bool around(float3 d, float3 centre, out float2 p)
{
    // Any level will do straight up or down.
    float3 level = abs(centre.y) < 0.999f ? float3(0.0f, 1.0f, 0.0f) : float3(0.0f, 0.0f, 1.0f);
    float3 left  = normalize(cross(level, centre));
    float3 up    = cross(centre, left);
    float  along = dot(d, centre);
    p = float2(-dot(d, left), dot(d, up)) / max(along, 1e-4f);
    return along > 0.0f;
}

float to_segment(float2 p, float2 a, float2 b)
{
    float2 ab = b - a;
    return length(p - a - ab * saturate(dot(p - a, ab) / dot(ab, ab)));
}

// How much of a pixel, `pixel` radians across, a line this far from its
// middle covers. Never thinner than a pixel.
float stroke(float distance, float pixel)
{
    return saturate(0.5f + (max(kLine, 0.5f * pixel) - distance) / pixel);
}

// A dot, and a cross with a gap about it.
float crosshair(float2 p, float pixel)
{
    float2 q     = abs(p);
    float  ticks = min(to_segment(q, float2(0.6f, 0.0f) * kDegree, float2(1.8f, 0.0f) * kDegree),
                       to_segment(q, float2(0.0f, 0.6f) * kDegree, float2(0.0f, 1.8f) * kDegree));
    return stroke(min(ticks, length(p)), pixel);
}

// A ring with a dot in it and a tick out to each side and up.
float prograde(float2 p, float pixel)
{
    float2 q    = float2(abs(p.x), p.y);
    float  ring = abs(length(p) - 1.0f * kDegree);
    float  tick = min(to_segment(q, float2(1.0f, 0.0f) * kDegree, float2(1.9f, 0.0f) * kDegree),
                      to_segment(q, float2(0.0f, 1.0f) * kDegree, float2(0.0f, 1.9f) * kDegree));
    return stroke(min(min(ring, tick), length(p)), pixel);
}

// A ring crossed out.
float retrograde(float2 p, float pixel)
{
    float2 q     = abs(p);
    float  ring  = abs(length(p) - 1.0f * kDegree);
    float  cross = to_segment(q, float2(0.0f, 0.0f), float2(0.7071f, 0.7071f) * kDegree);
    return stroke(min(ring, cross), pixel);
}

// The symbols over `shown`, display white 1. `velocity` is
// GpuFrame::screen_velocity; `pixel` how far apart neighbouring pixels'
// directions are, radians.
public float3 draw_hud(float3 shown, float3 d, float4 velocity, float pixel)
{
    if (velocity.w <= 0.0f)
    {
        return shown;
    }

    float2 p;
    if (velocity.w > 1.5f)
    {
        if (around(d, -velocity.xyz, p))
        {
            shown = lerp(shown, kRetrogradeColour, retrograde(p, pixel));
        }
        if (around(d, velocity.xyz, p))
        {
            shown = lerp(shown, kProgradeColour, prograde(p, pixel));
        }
    }
    if (around(d, float3(0.0f, 0.0f, 1.0f), p))
    {
        shown = lerp(shown, kCrosshairColour, crosshair(p, pixel));
    }
    return shown;
}
