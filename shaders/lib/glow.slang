// What glows by how hot it is: a ship's radiator skin. See Glow in
// render/components.hpp. The look is the one the Vera Rubin's file asks for
// (VERA_RUBIN.md, section 13), styled: at these temperatures the real thing would
// only ever look white.

module glow;

import lib.gpu_types;

// Metres to each side of where two quarters meet that they blend over.
static const float kQuarterBlend = 0.35f;

public bool glows(GpuObject object)
{
    return (object.morph_masks.z & 512u) != 0u;
}

// A blackbody's colour, linear, its luminance 1: Planck's law at one wavelength
// for each of red, green and blue, over the same at the white point's 6504 K.
float3 blackbody(float kelvin)
{
    static const float3 kSecond = float3(23587.0f, 26208.0f, 30744.0f);   // hc / (k * 610, 549, 468 nm), kelvin
    float3 colour = (exp(kSecond / 6504.0f) - 1.0f) / (exp(kSecond / kelvin) - 1.0f);
    return colour / dot(colour, float3(0.2126f, 0.7152f, 0.0722f));
}

// The kelvin at a place in mesh space: that of its quarter, x and z apart.
float heat_at(GpuObject object, float3 mesh_position)
{
    float4 at    = float4(mesh_position, 1.0f);
    float  x     = dot(object.morph, at);
    float  z     = dot(object.surface_map, at);
    float  right = smoothstep(-kQuarterBlend, kQuarterBlend, x);
    float  front = smoothstep(-kQuarterBlend, kQuarterBlend, z);
    float4 heat  = object.screen;   // +X -Z, -X -Z, -X +Z, +X +Z
    return lerp(lerp(heat.y, heat.x, right), lerp(heat.z, heat.w, right), front);
}

// Relative to the object's luminance, before its emission map.
public float3 glow_at(GpuObject object, float3 mesh_position)
{
    float kelvin = heat_at(object, mesh_position);
    float share  = kelvin / 2000.0f;
    float fourth = share * share * share * share;
    // Exactly nothing on a cold ship, whose captures even a trace would change.
    float seen = smoothstep(600.0f, 900.0f, kelvin);
    return 2.0f * fourth * fourth * seen * blackbody(max(0.85f * kelvin, 800.0f));
}
