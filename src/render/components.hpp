#pragma once

#include "assets/handle.hpp"
#include "assets/screen_quad.hpp"

namespace encke
{
    // What the renderer reads off an entity, beside its WorldTransform. The
    // renderer copies these out once a frame (render/extract) and never
    // touches the registry otherwise.

    // Draws one mesh with one material at the entity's world transform,
    // sized by its scale.
    struct Renderable
    {
        // Drawn once the mesh is resident. No material, or one whose maps
        // have not landed, draws with the flat factors below.
        MeshHandle     mesh;
        MaterialHandle material;

        // With a material these are glTF-style factors on its maps; without,
        // they are the whole material.
        f32vec3 albedo{1.0f};          // linear
        f32     roughness = 0.5f;
        f32vec3 emissive{0.0f};        // linear, HDR
        f32     metallic  = 0.0f;
    };

    // Beside a Renderable whose mesh carries morph targets: how far toward
    // them each vertex is drawn. A vertex moves from its own position at
    // `start` metres from the camera to its target at `end`, so a terrain
    // chunk has become its parent by the distance the parent replaces it.
    //
    // The masks say which of the 26 chunks around this one are drawn one LOD
    // coarser or finer, bit (dx + 1) + 3 (dy + 1) + 9 (dz + 1) for the chunk
    // at offset (dx, dy, dz). Vertices near a coarser neighbour are pulled
    // fully to their targets, the neighbour's own vertices, and near a finer
    // one held at their own, which the neighbour's targets are; within a
    // voxel of the face, where chunks share vertices, exactly, so the seam
    // closes whatever the distances say. Positions near a face are measured
    // in mesh space, where the chunk spans 0 to `extent` on each axis.
    struct Geomorph
    {
        f32 start  = 0.0f;
        f32 end    = 0.0f;
        f32 extent = 0.0f;   // metres
        f32 voxel  = 0.0f;   // metres
        u32 coarser = 0;
        u32 finer   = 0;

        // The chunk's corner, body-relative, less whole texture periods:
        // mesh space plus this is continuous across chunks and repeats
        // every material's tile, for projecting textures along the mesh
        // axes. Small, since it is taken in f64.
        f32vec3 period_offset{0.0f};

        // The cube face the chunk's centre points through, 0 to 2 for x, y
        // and z: which two coordinates its UVs are, when the vertex shader
        // takes them from the morphed position.
        u32 face = 1;
    };

    // A body's baked look from far off (terrain/surface_map): its albedo in
    // `material`'s albedo and its normal and roughness in its ORM slot. Beside
    // a Renderable, the object is shaded from it. With `impostor` the
    // object is the body itself, a sphere of `radius` about the entity's
    // origin, its Renderable's mesh only the shape the rasteriser covers the
    // sphere with; the map's heights, which the surface is raised by, run
    // from height.x over height.y metres. Otherwise it is a terrain chunk
    // whose voxels are wider than the map's texels, whose mesh space is
    // body space less `corner`.
    struct BodyMap
    {
        MaterialHandle material;
        f32vec3        corner{0.0f};
        f32            radius = 0.0f;
        f32vec2        height{0.0f, 1.0f};
        bool           impostor = false;
    };

    // What terrain chunks are drawn with: gravel, rock, grass, snow and sand,
    // blended by each vertex's weights (TerrainVertex::materials), each with
    // a flat linear colour drawn until its maps have landed. Every tile must
    // divide the period terrain UVs are offset by, or chunks' textures would
    // not meet.
    //
    // `roughness` is each material's floor: its map's roughness is remapped
    // into [floor, 1], which keeps the map's variation and loses the gloss
    // photo-scanned ground reads as when it lies under a low sun.
    struct TerrainPalette
    {
        array<MaterialHandle, 5> materials;
        array<f32vec3, 5>        albedo;
        array<f32, 5>            roughness;
    };

    // Beside a Renderable whose mesh is a view dome (DomeScreen): it shows
    // the scene's sensor camera (Scene::sensor), each texel the view along
    // its direction taken in the sensor's frame, +Z ahead, +Y up, +X the
    // viewer's left. A display, not a window: what is straight ahead on the
    // screen is the sensor's ahead, however the screen is turned. u runs
    // from `azimuth` on the viewer's left to -`azimuth`, v from
    // `elevation_high` down to `elevation_low`; radians.
    struct ViewScreen
    {
        f64 azimuth        = 0.0;
        f64 elevation_low  = 0.0;
        f64 elevation_high = 0.0;

        bool operator==(ViewScreen const&) const = default;
    };

    // Beside a Renderable that is one of the ship's displays: it shows `region`
    // of the instruments' image (render/instrument_atlas uv_region) while there
    // are instruments, and its own material otherwise. Its UVs run 0 to 1 over
    // the display, v down.
    struct InstrumentScreen
    {
        f32vec4 region{0.0f};

        // Its place among Scene::displays, and whether it has power: without,
        // it is dark glass, its own material (Scene::set_lit).
        u32  index = 0;
        bool lit   = true;

        // Where a finger could land on it (render/pointing); none for one
        // that the player's seat does not have.
        optional<ScreenQuad> touch;
    };

    // Beside a ViewScreen that can be switched off: its place among the ship's
    // domes, and whether it has power. Dark, it shows its own material.
    struct DomePower
    {
        u32  index = 0;
        bool lit   = true;
    };

    // Beside a Renderable whose material glows by how hot it is, its emission map
    // a mask over that. A ship's hot skin is several meshes and its quarters run
    // across them, so each is told apart by where it is in the ship's model:
    // `across_x` and `across_z` take mesh space, w 1, to x and z there.
    struct Glow
    {
        u32     index     = 0;      // its place among the ship's (Scene::set_glows)
        f32     luminance = 1.0f;   // cd/m^2 of a strength of 1, at 1834 K (lib/glow.slang)
        f32vec4 across_x{1.0f, 0.0f, 0.0f, 0.0f};
        f32vec4 across_z{0.0f, 0.0f, 1.0f, 0.0f};

        // Of the quarters at +X -Z, -X -Z, -X +Z and +X +Z. At 0 it is dark.
        f32vec4 kelvin{0.0f};
    };

    // On a model's node that the game moves (Scene::set_moves): a door, a leg, a
    // stick. Its Transform is its rest, as it was modelled, moved by a value along
    // or about the axis. Nothing collides with it where it goes: colliders are made
    // of its rest.
    struct MovingPart
    {
        u32     index  = 0;          // its place among the ship's
        bool    slides = false;      // metres; else degrees, by the right hand
        f64vec3 axis{0.0, 1.0, 0.0};   // its own, unit
        f64     scale = 1.0;         // its model's, for a slide
        f64vec3 position{0.0};       // at rest, as the Transform's
        f64quat rotation{1.0, 0.0, 0.0, 0.0};

        // Another that it goes along with, a child of the same parent, or null: a
        // leg's foot, whose own joint is its ankle alone.
        entt::entity carrier = entt::null;
    };

    // What an engine blows out behind it: a cone of glowing gas from the entity's
    // position along its -Z (shaders/plume.slang). Beside it, a Light of its own.
    struct Plume
    {
        u32 index     = 0;       // its place among the ship's (Scene::set_plumes)
        f32 radius    = 1.0f;    // metres, where it comes out
        f32 length    = 10.0f;   // metres, at a strength of 1
        f32 luminance = 1.0f;    // cd/m^2, likewise
        f32 light     = 0.0f;    // candela, likewise

        // 0 for none, and over 1 for an engine pushed past its full.
        f32 strength = 0.0f;
        // How much of its colour is neon's, 0 to 1. The rest is a hot blue-white.
        f32 neon = 0.0f;
        // The puffs a second that run down it, and where they are, 0 to 1.
        f32 pulses = 0.0f;
        f32 phase  = 0.0f;
    };

    // Beside a Renderable inside something without windows, such as a ship's
    // interior: the star, the sky and the ground do not reach it. It takes
    // render.json's cabin_ambient instead, and lamps as anything does.
    struct Indoors
    {
    };

    // A point light at the entity's world position, or a spot facing the
    // entity's -Z when cos_outer is above -1. Only spots cast shadows;
    // casts_shadow on a point light is ignored. The entity's scale is not
    // read.
    struct Light
    {
        f32vec3 colour{1.0f};          // linear
        f32     intensity = 1.0f;      // candela
        f32     radius    = 5.0f;      // metres; influence cut to zero here

        // Cone half-angles as cosines. The defaults make a point light.
        f32 cos_inner = -1.0f;
        f32 cos_outer = -2.0f;

        // Shadowed only while the camera is within shadow_range of the light,
        // and only if it wins one of the config::kMaxShadowedSpots slots.
        bool casts_shadow = false;
        f64  shadow_range = 40.0;

        // What it lights, by Indoors: a lamp without a shadow shines through a
        // ship's walls, and this keeps it to its own side of them.
        enum class Reach : u32
        {
            Everything,
            Indoors,
            Outdoors,
        };
        Reach reach = Reach::Everything;
    };
}
