// Deferred lighting. One thread per pixel: rebuild the view-space position
// from depth, find the pixel's cluster, shade against that cluster's lights,
// and add the result onto the emissive already in the HDR target. The sun is
// shadowed through its cascades, and a spot through its own map when the CPU
// picked it as one of the shadowed few.
//
// debug_view:
//   0  clustered lighting
//   1  brute force -- every light, no clusters. Must match 0; any difference
//      is a cluster assignment bug.
//
// The visualisations (cluster heat, normals, motion) are not modes of this
// pass; they are drawn into their own images by debug_views.slang.

import lib.atmosphere;
import lib.bindless;
import lib.cluster;
import lib.cutout;
import lib.gpu_types;
import lib.normal;
import lib.pbr;
import lib.screen;
import lib.shadow;

float3 shade_light(Surface surface, float3 position, bool indoors, GpuLight light, GpuFrame frame)
{
    if (light.reach == (indoors ? 2u : 1u))
    {
        return 0.0f;
    }

    float3 to_light = light.position_radius.xyz - position;
    float  distance = length(to_light);
    float  radius   = light.position_radius.w;
    if (distance >= radius)
    {
        return 0.0f;
    }

    float3 direction = to_light / distance;
    float  cone      = spot_cone(-direction, light.direction_cos_outer.xyz,
                                 light.direction_cos_outer.w, light.cos_inner);
    if (cone <= 0.0f || dot(surface.normal, direction) <= 0.0f)
    {
        return 0.0f;
    }

    float shadow = light.shadow == kNoShadow
                       ? 1.0f
                       : spot_visibility(light.shadow, position, surface.normal, frame);

    float3 radiance = light.colour_intensity.rgb * light.colour_intensity.w *
                      point_attenuation(distance, radius) * cone * shadow;
    return shade(surface, direction, radiance);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void compute_main(uint3 id : SV_DispatchThreadID)
{
    GpuFrame frame = load_frame();

    uint2 pixel = id.xy;
    if (any(float2(pixel) >= frame.screen.xy))
    {
        return;
    }

    RWTexture2D<float4> hdr   = g_images[NonUniformResourceIndex(push.hdr_storage)];
    int3                texel = int3(pixel, 0);

    float depth = g_textures[NonUniformResourceIndex(push.gbuffer_depth)].Load(texel).r;

    // Reversed-Z clears to 0.0, which with an infinite far plane is exactly
    // "nothing was drawn here". Leave the HDR value, which is the clear colour.
    if (depth <= 0.0f)
    {
        return;
    }

    float  distance = distance_from_depth(depth, frame);
    float2 ndc      = fragment_to_ndc(float2(pixel) + 0.5f, frame.screen.xy);
    float3 position = view_at(ndc, distance, frame);

    float4 albedo_ao = g_textures[NonUniformResourceIndex(push.gbuffer_albedo)].Load(texel);
    float2 encoded   = g_textures[NonUniformResourceIndex(push.gbuffer_normal)].Load(texel).rg;
    float2 material  = g_textures[NonUniformResourceIndex(push.gbuffer_material)].Load(texel).rg;

    // Black, all metal and wholly occluded reflects nothing: a surface that
    // only glows, as a view screen does. Its emission is in the target.
    if (all(albedo_ao <= 0.0f) && material.g >= 1.0f)
    {
        hdr[pixel] = float4(hdr[pixel].rgb, 1.0f);
        return;
    }

    Surface surface;
    surface.albedo   = albedo_ao.rgb;
    surface.ao        = albedo_ao.a;
    surface.normal    = decode_normal(encoded);
    surface.to_eye    = normalize(-position);
    surface.roughness = material.r;
    surface.metallic  = material.g;

    uint cluster = cluster_of(pixel, distance, frame);

    // With air, sunlight reaches this point through it, and the environment
    // is what ambient_main in atmosphere.slang made of the sky this frame.
    float3 sun_light  = frame.sun_radiance.rgb;
    float3 env_sky    = frame.env_sky.rgb;
    float3 env_ground = frame.env_ground.rgb;
    bool   indoors    = hdr[pixel].a <= 0.0f;
    if (indoors)
    {
        // Indoors: nothing from outside, the sun included, but the cabin's
        // own light from every side.
        sun_light  = 0.0f;
        env_sky    = frame.cabin.rgb;
        env_ground = frame.cabin.rgb;
    }
    else if (atmosphere_present(frame))
    {
        GpuAtmosphere       a       = load_atmosphere(frame);
        RWByteAddressBuffer ambient = g_rw_buffers[NonUniformResourceIndex(a.handles.z)];
        env_sky    = asfloat(ambient.Load3(0u));
        env_ground = asfloat(ambient.Load3(16u));
        sun_light *= sun_transmittance(frame, a, position * 0.001f);
    }

    // Far over a planet its own light takes the environment's place, and has a
    // direction and a shadow.
    float3 planet_light = 0.0f;
    if (!indoors)
    {
        env_sky      *= frame.env_up.w;
        env_ground   *= frame.env_up.w;
        planet_light  = frame.planet_radiance.rgb;
        if (frame.planet_radiance.w > 0.0f && atmosphere_present(frame))
        {
            planet_light = asfloat(g_rw_buffers[NonUniformResourceIndex(load_atmosphere(frame).handles.z)].Load3(32u));
        }
    }

    float3 lit = shade_environment(surface, frame.env_up.xyz, env_sky, env_ground);

    if (any(planet_light > 0.0f))
    {
        float3 planet = shade_planet(surface, frame.planet_direction.xyz, frame.planet_direction.w, planet_light);
        if (any(planet > 0.0f))
        {
            float noise  = cutout_noise(float2(pixel), frame.post.y);
            lit         += planet * planet_visibility(position, surface.normal, noise, frame);
        }
    }

    float3 sun = frame.sun_direction.xyz;
    if (any(sun_light > 0.0f) && dot(surface.normal, sun) > 0.0f)
    {
        lit += shade(surface, sun, sun_light) * sun_visibility(position, surface.normal, frame);
    }

    if (push.debug_view == 1u)
    {
        for (uint light = 0; light < frame.counts.x; ++light)
        {
            lit += shade_light(surface, position, indoors, load_light(light), frame);
        }
    }
    else
    {
        uint max_lights = frame.cluster_grid.w;
        uint count = g_rw_buffers[NonUniformResourceIndex(push.cluster_counts)].Load(cluster * 4u);
        RWByteAddressBuffer lists = g_rw_buffers[NonUniformResourceIndex(push.cluster_lights)];

        for (uint i = 0; i < count; ++i)
        {
            uint light = lists.Load((cluster * max_lights + i) * 4u);
            lit += shade_light(surface, position, indoors, load_light(light), frame);
        }
    }

    hdr[pixel] = float4(hdr[pixel].rgb + lit, 1.0f);
}
