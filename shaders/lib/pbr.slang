// Metallic-roughness BRDF: GGX distribution, height-correlated Smith
// visibility, Schlick Fresnel, Lambert diffuse. The standard real-time model;
// nothing clever yet.

module pbr;

static const float kPi = 3.14159265358979f;

public struct Surface
{
    public float3 albedo;
    public float3 normal;      // view space, unit
    public float3 to_eye;      // view space, unit
    public float  roughness;   // perceptual
    public float  metallic;
    public float  ao;
};

float d_ggx(float n_dot_h, float alpha)
{
    float a2 = alpha * alpha;
    float d  = n_dot_h * n_dot_h * (a2 - 1.0f) + 1.0f;
    return a2 / max(kPi * d * d, 1e-7f);
}

// Height-correlated Smith, already divided by 4 * NdotL * NdotV.
float v_smith(float n_dot_v, float n_dot_l, float alpha)
{
    float a2 = alpha * alpha;
    float gv = n_dot_l * sqrt(n_dot_v * n_dot_v * (1.0f - a2) + a2);
    float gl = n_dot_v * sqrt(n_dot_l * n_dot_l * (1.0f - a2) + a2);
    return 0.5f / max(gv + gl, 1e-7f);
}

float3 f_schlick(float v_dot_h, float3 f0)
{
    return f0 + (1.0f - f0) * pow(1.0f - v_dot_h, 5.0f);
}

// Outgoing radiance from one light arriving from `to_light` with `radiance`
// already attenuated.
public float3 shade(Surface s, float3 to_light, float3 radiance)
{
    float3 h       = normalize(to_light + s.to_eye);
    float  n_dot_l = saturate(dot(s.normal, to_light));
    float  n_dot_v = max(dot(s.normal, s.to_eye), 1e-4f);
    float  n_dot_h = saturate(dot(s.normal, h));
    float  v_dot_h = saturate(dot(s.to_eye, h));

    if (n_dot_l <= 0.0f)
    {
        return 0.0f;
    }

    // Perceptual roughness squared; clamped so a perfect mirror does not
    // collapse the specular lobe to a single texel of NaN.
    float alpha = max(s.roughness * s.roughness, 0.002f);

    float3 f0       = lerp(float3(0.04f), s.albedo, s.metallic);
    float3 fresnel  = f_schlick(v_dot_h, f0);
    float3 specular = d_ggx(n_dot_h, alpha) * v_smith(n_dot_v, n_dot_l, alpha) * fresnel;
    float3 diffuse  = (1.0f - fresnel) * (1.0f - s.metallic) * s.albedo / kPi;

    return (diffuse + specular) * radiance * n_dot_l;
}

// Karis's analytic fit of the split-sum environment BRDF ("Physically Based
// Shading on Mobile", 2014): the scale and bias on F0 that the usual lookup
// texture would give, including the Fresnel rise at grazing angles.
float3 env_brdf(float3 f0, float roughness, float n_dot_v)
{
    const float4 c0 = float4(-1.0f, -0.0275f, -0.572f, 0.022f);
    const float4 c1 = float4(1.0f, 0.0425f, 1.04f, -0.04f);

    float4 r    = roughness * c0 + c1;
    float  a004 = min(r.x * r.x, exp2(-9.28f * n_dot_v)) * r.x + r.y;
    float2 ab   = float2(-1.04f, 1.04f) * a004 + r.zw;
    return f0 * ab.x + ab.y;
}

// Light from the environment: `sky` radiance above the horizon, `ground`
// below, `up` pointing away from the ground. Stands in for bounce light and
// reflections until there is anything better; it knows nothing of nearby
// objects.
//
// Diffuse is exact for that environment: a Lambertian surface sees the two
// halves in proportion 0.5 +- 0.5 n.up. Specular reads the environment along
// the reflected view ray, with the horizon softened by roughness -- a hard
// line for a mirror, the diffuse blend at full roughness -- which is a rough
// prefilter, not a convolution with the GGX lobe.
public float3 shade_environment(Surface s, float3 up, float3 sky, float3 ground)
{
    float n_dot_v = max(dot(s.normal, s.to_eye), 1e-4f);
    float alpha   = s.roughness * s.roughness;

    float3 f0      = lerp(float3(0.04f), s.albedo, s.metallic);
    float3 scale   = env_brdf(f0, s.roughness, n_dot_v);

    float3 irradiance = lerp(ground, sky, 0.5f + 0.5f * dot(s.normal, up));
    float3 diffuse    = (1.0f - scale) * (1.0f - s.metallic) * s.albedo * irradiance * s.ao;

    float3 reflected = reflect(-s.to_eye, s.normal);
    float  width     = max(alpha, 0.01f);
    float3 incoming  = lerp(ground, sky, saturate(0.5f + 0.5f * dot(reflected, up) / width));

    // Lagarde's specular occlusion from ambient occlusion: tight lobes
    // escape a crevice that a diffuse hemisphere would not.
    float occlusion = saturate(pow(n_dot_v + s.ao, exp2(-16.0f * alpha - 1.0f)) - 1.0f + s.ao);

    return diffuse + scale * incoming * occlusion;
}

// The share of a full sky's light that a surface gets from a sphere of even
// radiance, by the cosine `n_dot_c` between its normal and the sphere's centre
// and the sine `s` of the sphere's angular radius. Exact, the part of the
// sphere under the surface's own horizon left out, so light goes on falling
// past 90 degrees off a wide one. Quilez, "sphere ambient occlusion", 2006.
float sphere_share(float n_dot_c, float s)
{
    float s2 = s * s;
    // Wholly over the horizon, or so small that crossing it does not show.
    if (n_dot_c >= s || s2 < 1e-4f)
    {
        return saturate(n_dot_c) * s2;
    }
    if (n_dot_c <= -s)
    {
        return 0.0f;
    }

    float h2   = 1.0f / s2;
    float past = max(h2 - 1.0f, 1e-6f);
    float k2   = max(1.0f - h2 * n_dot_c * n_dot_c, 0.0f);
    float turn = acos(clamp(-n_dot_c * sqrt(past / max(1.0f - n_dot_c * n_dot_c, 1e-6f)), -1.0f, 1.0f));
    return saturate(((n_dot_c * turn - sqrt(k2 * past)) * s2 + atan(sqrt(k2 / past))) / kPi);
}

// Light from a planet: a sphere of even `radiance` toward `to_planet`, `s` the
// sine of its angular radius. The diffuse is exact. The specular looks for the
// disc along the reflected view ray, its edge softened by roughness and its
// light spread over a lobe wider than it, as shade_environment does with the
// horizon, which this becomes when the planet fills half the sky.
public float3 shade_planet(Surface s, float3 to_planet, float sine, float3 radiance)
{
    float n_dot_v = max(dot(s.normal, s.to_eye), 1e-4f);
    float alpha   = s.roughness * s.roughness;

    float3 f0      = lerp(float3(0.04f), s.albedo, s.metallic);
    float3 scale   = env_brdf(f0, s.roughness, n_dot_v);
    float  share   = sphere_share(dot(s.normal, to_planet), sine);
    float3 diffuse = (1.0f - scale) * (1.0f - s.metallic) * s.albedo * share * s.ao;

    float  width     = max(alpha, 0.01f);
    float  edge      = sqrt(max(1.0f - sine * sine, 0.0f));
    float3 reflected = reflect(-s.to_eye, s.normal);
    float  seen      = saturate(0.5f + 0.5f * (dot(reflected, to_planet) - edge) / width) *
                       min(1.0f, sine * sine / (width * width));
    float  occlusion = saturate(pow(n_dot_v + s.ao, exp2(-16.0f * alpha - 1.0f)) - 1.0f + s.ao);

    return (diffuse + scale * seen * occlusion) * radiance;
}

// Inverse-square with a smooth window to zero at `radius`, so a light's
// influence is finite and can be bounded by a cluster sphere test. Karis 2013.
public float point_attenuation(float distance, float radius)
{
    float ratio  = distance / radius;
    float window = saturate(1.0f - ratio * ratio * ratio * ratio);
    return window * window / max(distance * distance, 1e-4f);
}

// Spot cone falloff: 1 inside the inner half-angle, 0 outside the outer, a
// squared ramp between. `from_light` is the unit direction from the light to
// the surface. A point light passes cos_outer < -1, which is never reached.
public float spot_cone(float3 from_light, float3 axis, float cos_outer, float cos_inner)
{
    float ramp = saturate((dot(from_light, axis) - cos_outer) / max(cos_inner - cos_outer, 1e-4f));
    return ramp * ramp;
}
