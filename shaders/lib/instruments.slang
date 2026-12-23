// The ship's instruments, as drawn into one image by ui/instruments and laid
// out by render/instrument_atlas.hpp. The image is linear once sampled, its
// colour already multiplied by its coverage.

module instruments;

import lib.bindless;
import lib.gpu_types;

// The most taps across a pixel, each way.
static const int kMaxTaps = 5;

public bool instruments_drawn(GpuFrame frame)
{
    return frame.screen_images.z != 0xFFFFFFFFu;
}

// `region`, xy its corner and zw its size in the image, at `uv` within it.
// The image has no mips: a pixel that covers several texels averages over
// them, so that small text far off does not crawl.
public float4 sample_instruments(GpuFrame frame, float4 region, float2 uv, float2 uv_dx, float2 uv_dy)
{
    Texture2D<float4> image  = g_textures[NonUniformResourceIndex(frame.screen_images.z)];
    SamplerState      filter = g_samplers[NonUniformResourceIndex(frame.screen_images.y)];

    float2 size  = frame.instruments.yz;
    float2 inset = 0.5f / size;
    float2 dx    = uv_dx * region.zw;
    float2 dy    = uv_dy * region.zw;

    // A tap is itself two texels wide.
    float  across = max(length(dx * size), length(dy * size));
    int    taps   = clamp(int(ceil(across / 1.5f)), 1, kMaxTaps);
    float4 sum    = 0.0f;
    for (int y = 0; y < taps; ++y)
    {
        for (int x = 0; x < taps; ++x)
        {
            float2 off = (float2(float(x), float(y)) + 0.5f) / float(taps) - 0.5f;
            float2 at  = region.xy + uv * region.zw + dx * off.x + dy * off.y;
            sum += image.SampleLevel(filter, clamp(at, region.xy + inset, region.xy + region.zw - inset), 0.0f);
        }
    }
    return sum / float(taps * taps);
}
