#pragma once

// Mirrored member-for-member in shaders/lib/gpu_types.slang. Change one side,
// change the other; the static_asserts pin sizes, not meaning.
//
// Every member is 16 bytes or a multiple of it, so C++ packing, std430, scalar
// layout and Slang's ByteAddressBuffer Load<T> all agree with no padding rules
// in play. Matrices are written as GLM's column-major f32mat4, which in memory
// is exactly four consecutive columns -- the shader side reads them as four
// float4 columns and multiplies by hand, so no matrix-layout flag can
// transpose them.
//
// Everything is in VIEW space. World positions are f64 on the CPU and are
// composed through the view matrix in f64 before being narrowed, so the GPU
// never sees a large coordinate. See render/camera.hpp.

namespace encke::gpu
{
    struct Frame
    {
        f32mat4 projection;          // view -> clip, infinite reversed-Z
        f32vec4 screen;              // xy size in px, zw 1/size
        f32vec4 cluster_depth;       // x near, y far, z log scale, w log bias
        u32vec4 cluster_grid;        // xyz grid dims, w max lights per cluster
        f32vec4 sun_direction;       // view space, pointing toward the sun
        f32vec4 sun_radiance;        // linear rgb, illuminance (lux) folded in
        // The environment, standing in for everything but the lights: sky
        // above the horizon, ground below. Filled and reflected by lighting.
        f32vec4 env_up;              // view space, unit: away from the ground; w how much of the
                                     // environment lights what is outdoors, 0 to 1
        f32vec4 env_sky;             // linear rgb radiance above the horizon
        f32vec4 env_ground;          // linear rgb radiance below it
        u32vec4 counts;              // x light count, y cascade count, z max objects, w the planet's
                                     // shadow view, or kNoShadow
        f32vec4 shadow;              // x shadow distance, y fade start, z normal offset (texels),
                                     // w 1 to take a pixel's cascade as the first whose map holds
                                     // it, 0 by its view depth against each cascade's far

        // Auto-exposure; see assets/config/render.json for what each one means.
        f32vec4 exposure_range;      // x log2 min luminance, y log2 range, z low, w high percentile
        f32vec4 exposure_adapt;      // x frame seconds, y speed brighter, z darker, w compensation EV
        f32vec4 exposure_limits;     // x min EV100, y max EV100, z 1 = jump to target,
                                     // w EV100 to start from when jumping

        // x the Atmosphere buffer, or kNoAtmosphere when the camera sees
        // none; y the transmittance LUT, z the multiple-scattering LUT, both
        // sampled; w their sampler, linear and clamped.
        u32vec4 atmosphere;

        // TAA. `projection` above is jittered by taa.xy; view_at takes it
        // back out. x, y this frame's jitter in NDC; z 1 when the history
        // is to be discarded; w the exposure to pre-expose by before anything
        // was metered.
        f32vec4 taa;
        // x the history to read, sampled; y the history to write, storage;
        // z the adapted EV100 image, sampled, or ~0 when there is none yet;
        // w a linear clamped sampler, for the history.
        u32vec4 taa_images;
        // A view-space direction this frame to last frame's clip space, by
        // the camera's rotation alone: reprojects the sky, where nothing was
        // drawn and there is no motion vector.
        f32mat4 sky_reprojection;

        // x CAS sharpening in tonemap, 0 to 1; 0 skips it. y which of TAA's
        // jitter points this frame has, 0 without TAA: it turns the noise that
        // cuts distant holes (lib/cutout). zw unused.
        f32vec4 post;

        // x the TerrainMaterial buffer, kTerrainMaterialCount of them, or
        // ~0 with none; y a surface map's face size in texels, z its
        // border (terrain/surface_map); w unused.
        u32vec4 terrain;

        // x the DebugVertex buffer, two per line, or ~0 with none. yzw
        // unused.
        u32vec4 debug;

        // The sensor's view, which every view screen (objects flagged 8)
        // shows. A direction in the sensor's frame to its clip space,
        // unjittered, by rotation alone: the view is at infinity.
        f32mat4 screen_projection;
        // x the sensor's display image, sampled, or ~0 when it was not
        // drawn this frame; y a linear clamped sampler; z the instruments'
        // image, sampled, or ~0 with none. w unused.
        u32vec4 screen_images;
        // The flying symbols on every view screen (lib/hud): xyz where the
        // ship is heading, in the sensor's frame, unit; w 0 for none of
        // them, 1 for the crosshair alone, 2 for the heading's markers too.
        f32vec4 screen_velocity;
        // The environment of objects flagged 16, above and below alike:
        // linear rgb radiance. w unused.
        f32vec4 cabin;
        // The instruments (render/instrument_atlas): x the luminance of a
        // display's white, cd/m^2; yz the image's size in texels. w unused.
        f32vec4 instruments;
        // Their part that lies over every view screen, in the screens' own
        // UVs: xy its corner in the image, zw its size, as UVs.
        f32vec4 dome_region;

        // The planet's light on what is outdoors, encke::Planetlight: xyz
        // toward it, view space, unit, w the sine of its angular radius; its
        // linear rgb radiance, zero without one; and of its shadow, x the blur
        // to each side and y how far off a caster gives that much, metres, zw
        // unused. The radiance's w is over 0 when the planet is the one with
        // the atmosphere: ambient_main then works the radiance out, air and
        // all, and w is the share of it to use.
        f32vec4 planet_direction;
        f32vec4 planet_radiance;
        f32vec4 planet_shadow;

        // The sun's maps of single ships, which are in no cascade: x the first
        // one's shadow view, y how many. zw unused.
        u32vec4 ship_shadows;

        // A view-space direction to the world's, by rotation alone: what the
        // stars are fixed to (lib/stars).
        f32mat4 view_to_world;
        // x a faint star's brightness, in display values; y how many cells of
        // the sky have one; z a star's radius in pixels. w unused.
        f32vec4 stars;
    };

    // One end of a debug line, in view space like everything else. The
    // colour is sRGB bytes, red in the lowest.
    struct DebugVertex
    {
        f32vec3 position;
        u32     colour;
    };

    // One of the ground's materials, which the G-buffer blends by each
    // terrain vertex's weights, in TerrainVertex::materials's order after
    // gravel: gravel, rock, grass, snow, sand.
    struct TerrainMaterial
    {
        u32vec4 textures;            // x albedo, y normal, z ORM, sampled; x kNoTexture until
                                     // all three have landed, and then none is read
        f32vec4 params;              // x 1 / tile width (m); yzw linear albedo when untextured
        f32vec4 surface;             // x roughness floor: the map's roughness is remapped into
                                     // [x, 1]; yzw unused
    };

    inline constexpr u32 kTerrainMaterialCount = 5;

    inline constexpr u32 kNoAtmosphere = ~0u;

    // The atmosphere the camera sees (encke::Atmosphere), in kilometres,
    // which keeps squared planet radii inside f32's range with digits to
    // spare. The camera's altitude comes from f64: its distance from the
    // centre, a large number, differenced in f32 would be off by metres.
    struct Atmosphere
    {
        f32vec4 planet;              // xyz the body's centre in view space, w its radius
        f32vec4 shell;               // x top radius, y camera altitude above the radius,
                                     // z cos of the sun's angular radius, w its disk's solid angle (sr)
        f32vec4 rayleigh;            // rgb scattering per km, w scale height
        f32vec4 mie;                 // rgb scattering per km, w scale height
        f32vec4 mie_absorption;      // rgb per km, w phase asymmetry g
        f32vec4 ozone;               // rgb absorption per km, w altitude of the tent's apex
        f32vec4 ground;              // rgb the body's albedo, w half the ozone tent's base
        f32vec4 surroundings;        // rgb the nearest body's albedo, w its sky fill
        u32vec4 handles;             // x transmittance, y multiple scattering, storage images;
                                     // z the ambient buffer, writable: sky, then ground radiance;
                                     // w the sky-view LUT, storage
        u32vec4 sky_view;            // x the sky-view LUT, sampled; y 1 when the camera is in
                                     // the air and the LUT was built this frame
    };

    // Point and spot lights share one struct and one clustered path. A point
    // light is a spot whose cone never cuts off: cos_outer below -1.
    struct Light
    {
        f32vec4 position_radius;     // view-space xyz, w influence radius (m)
        f32vec4 colour_intensity;    // linear rgb, w luminous intensity (cd)
        f32vec4 direction_cos_outer; // view-space unit axis, w cos(outer half-angle)
        f32     cos_inner;           // cos(inner half-angle); full intensity inside
        u32     shadow;              // index into the shadow views, or kNoShadow
        u32     reach;               // encke::Light::Reach: 0 everything, 1 what is indoors, 2 what is not
        u32     pad0;
    };

    inline constexpr u32 kNoShadow = ~0u;

    // An engine's plume (encke::Plume), each an instance of kPlumeVertices.
    struct Plume
    {
        f32vec4 position_radius;     // view-space xyz, w the nozzle's radius (m)
        f32vec4 along_length;        // view-space unit direction it blows in, w how far (m)
        f32vec4 radiance;            // linear rgb of it at the nozzle; w where its puffs are, 0 to 1
        f32vec4 puffs;               // x how deep they are, 0 for a steady plume; yzw unused
    };

    // Two cones of kRings by kSides quads, and the glow at the nozzle
    // (shaders/plume.slang, which has the same numbers).
    inline constexpr u32 kPlumeVertices = 2 * 24 * 32 * 6 + 6;

    // One shadow map: a sun cascade (orthographic) or a spot (perspective).
    // The lighting pass takes a view-space position straight to the map's clip
    // space with view_to_clip; the world never appears.
    struct ShadowView
    {
        f32mat4 view_to_clip;
        // x: cascade far view distance (unused for spots)
        // y: texel footprint in metres; for a spot, per metre from the light
        // z: strength, 0 to 1, for fading out at the range limit; 0 for a map
        //    not drawn this frame, which must not be sampled
        // w: 1 for perspective (spot), 0 for orthographic (cascade)
        f32vec4 params;
        u32vec4 image;               // x bindless sampled image
    };

    // Material values are glTF-style factors: with textures they multiply
    // what is sampled, without they are the material.
    struct Object
    {
        f32mat4 mvp;
        f32mat4 prev_mvp;            // for motion vectors
        f32mat4 model_view;          // view * model; 3x3 used, for tangents
        f32mat4 normal_view;         // inverse-transpose(view * model); 3x3 used
        f32vec4 albedo_roughness;    // linear rgb, a roughness
        f32vec4 emissive_metallic;   // linear HDR rgb, a metallic

        // Bindless sampled images: x albedo, y normal, z occlusion-
        // roughness-metalness, w emission. x is kNoTexture on an untextured
        // object, and then none of the others is read. On a textured one, y
        // and w may still be kNoTexture, and are then skipped.
        u32vec4 textures;

        // xyz the object's scale divided by the tile's width in metres; w the
        // tile's width over its height. Stretches mesh UVs, which are metres
        // at unit scale, into tile repeats.
        f32vec4 texture_scale;

        // Geomorph, as encke::Geomorph: x start distance, y 1 / (end -
        // start), z chunk extent, w voxel, all metres.
        f32vec4 morph;
        // A terrain chunk's: x coarser neighbours, y finer; z flags, 1 to
        // morph, 2 to blend the terrain palette, 4 to shade from its body's
        // surface map instead, none of these for anything not terrain; 8,
        // not terrain, to show the sensor's view (Frame::screen); 16, not
        // terrain, indoors, lit by Frame::cabin and lamps alone; 32, not
        // terrain, one of the ship's displays; w the bindless TerrainVertex
        // buffer. With flag 64, not terrain: x is an occlusion map, R, to read
        // with the second UV set the mesh has in that buffer
        // (second_uv_vertex). 128, not terrain, has holes where the albedo
        // map's alpha is under period_offset.x, and 256, beside it, is seen
        // from both sides. 512, not terrain, glows by how hot it is (Glow):
        // morph is then its across_x, surface_map its across_z, screen its
        // kelvin and emissive_metallic's rgb its luminance.
        u32vec4 morph_masks;
        // Terrain: xyz Geomorph::period_offset, added to mesh positions for
        // the triplanar rock and the cube-projected UVs; w Geomorph::face.
        // With flag 128: x the alpha cutoff.
        f32vec4 period_offset;
        // Shaded from a body's surface map (BodyMap), whose albedo is then
        // textures.x and whose normal, roughness and height textures.z. A
        // chunk's xyz is its corner, body-relative, so mesh space plus this
        // is body space; an impostor's xy the lowest height and the span
        // above it that the map's heights run across. w the body's radius,
        // which an impostor is the sphere of.
        f32vec4 surface_map;
        // A view screen's own (ViewScreen), with flag 8: x azimuth at u = 0,
        // positive to the viewer's left; y elevation at v = 0; z the
        // elevation span down to v = 1, all radians; w the luminance of
        // display white, cd/m^2. Per screen, beside whatever else each
        // screen shows of its own. With flag 32, a display's part of the
        // instruments' image, as Frame::dome_region.
        f32vec4 screen;
    };

    inline constexpr u32 kNoTexture = ~0u;

    // One struct for every pass; each pass reads the fields it needs. All
    // pipelines share one push range, so this is pushed once per pass. Draws
    // carry their object index as firstInstance, not in here.
    struct Push
    {
        u32 frame;
        u32 objects;
        u32 lights;
        u32 cluster_counts;

        u32 cluster_lights;
        u32 gbuffer_albedo;
        u32 gbuffer_normal;
        u32 gbuffer_material;

        u32 gbuffer_depth;
        u32 hdr_storage;
        u32 hdr_sampled;
        u32 plumes;                  // Plume per plume that burns; the plume pass's alone

        f32 exposure;
        u32 debug_view;
        u32 gbuffer_motion;
        u32 debug_target;            // storage image a debug_views dispatch writes

        // UI overlay (ui/imgui_vulkan). Pixel -> NDC is xy * scale + translate.
        f32vec4 ui_transform;        // xy scale, zw translate
        u32     ui_texture;          // bindless sampled image
        u32     ui_sampler;          // bindless sampler
        u32     ui_encode_srgb;      // nonzero: target is UNORM, encode in-shader
        f32     debug_gain;          // motion view magnification

        u32 shadow_views;            // ShadowView per map, cascades first
        u32 shadow_matrices;         // f32mat4 per (shadow view, object): object -> map clip,
                                     // at view * kMaxObjects + object, which the shadow
                                     // pass's firstInstance carries.
        u32 shadow_sampler;          // comparison sampler

        // 1x1 R32F holding the adapted EV100. Patched per pass like
        // debug_target: its storage handle for the exposure pass, its sampled
        // handle for tonemap. kInvalid in tonemap means use `exposure` above,
        // the scene's fixed value.
        u32 exposure_image;

        // Only the exposure passes read this.
        u32 exposure_histogram;      // u32 per bin, writable

        // Trilinear anisotropic repeat, for every material texture.
        u32 material_sampler;

        // Tonemap curve, as encke::Tonemap. Only tonemap reads it.
        u32 tonemap;
    };

    static_assert(sizeof(Frame) == 720);
    static_assert(sizeof(DebugVertex) == 16);
    static_assert(sizeof(TerrainMaterial) == 48);
    static_assert(sizeof(Atmosphere) == 160);
    static_assert(sizeof(Light) == 64);
    static_assert(sizeof(Plume) == 64);
    static_assert(sizeof(ShadowView) == 96);
    static_assert(sizeof(Object) == 400);
    static_assert(sizeof(Push) == 124,"must fit the 128-byte guaranteed minimum");
}
