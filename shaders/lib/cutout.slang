// Holes cut by a texture's alpha: glTF's MASK. The G-buffer and shadow passes
// both cut by this, so a grating casts the shadow of its bars.
//
// Seen near, the edge is where alpha crosses the material's cutoff. Seen small,
// a pixel covers bars and holes both, and its alpha is the share of it that is
// solid. One cutoff would then make a whole mesh solid or nothing, since far
// enough off every texel holds the same share. There the cutoff is a noise
// instead, so that share of the pixels passes, a different set each frame in the
// G-buffer, which TAA averages into a mesh half seen through.

module cutout;

import lib.bindless;
import lib.gpu_types;

public bool is_double_sided(GpuObject object)
{
    return (object.morph_masks.z & 256u) != 0u;
}

// Jimenez's interleaved gradient noise, in [0, 1): any 3x3 pixels hold values
// spread evenly over it, which TAA's neighbourhood and the shadows' filter are.
// Each `phase` turns it on by the golden ratio, spreading a pixel's values too.
public float cutout_noise(float2 pixel, float phase)
{
    return frac(52.9829189f * frac(dot(pixel, float2(0.06711056f, 0.00583715f))) + phase * 0.61803399f);
}

// Whether the object is solid at `uv`. `pixel` is SV_Position's. Fragment
// stage, before anything is discarded: it takes derivatives.
public bool cutout_solid(GpuObject object, float2 uv, float2 pixel, float phase)
{
    Texture2D<float4> map    = g_textures[NonUniformResourceIndex(object.textures.x)];
    SamplerState      filter = g_samplers[NonUniformResourceIndex(push.material_sampler)];
    float             alpha  = map.Sample(filter, uv).a;

    // Texels a pixel spans, along its longer axis whatever the anisotropy:
    // that is what the sample was averaged over.
    uint width;
    uint height;
    map.GetDimensions(width, height);
    float2 size  = float2(width, height);
    float2 dx    = ddx(uv) * size;
    float2 dy    = ddy(uv) * size;
    float  level = 0.5f * log2(max(max(dot(dx, dx), dot(dy, dy)), 1e-12f));

    // From the cutoff at a texel a pixel to all noise at two.
    float threshold = lerp(object.period_offset.x, cutout_noise(pixel, phase), saturate(level));
    return alpha >= max(threshold, 1.0f / 512.0f);
}
