#pragma once

#include "render/camera.hpp"
#include "render/components.hpp"
#include "world/bodies.hpp"

namespace encke
{
    class AssetManager;
    class Scene;

    // The boundary between the scene and the renderer. Once a frame the
    // renderer copies what it draws out of the registry into flat arrays,
    // and reads nothing of the registry after that. World space and f64,
    // like the scene: nothing is narrowed until the renderer has composed
    // it with the view.

    struct RenderObject
    {
        entt::entity entity = entt::null;   // keys the renderer's own per-object state
        f64mat4      model{1.0};            // world
        f32vec3      scale{1.0f};           // the entity's, for texture stretching

        // World bounding sphere, for shadow caster culling: around the
        // mesh's box, so exact for the cube at any scale and loose for the
        // sphere.
        f64vec3 bounds_centre{0.0};
        f64     bounds_radius = 0.0;

        Renderable           renderable;
        optional<Geomorph>   geomorph;
        optional<BodyMap>    body_map;
        optional<ViewScreen> screen;   // when the scene has a sensor to show

        // Indoors, or a body in a ship's space: no light from outside.
        bool indoors = false;

        optional<InstrumentScreen> display;
        optional<Glow>             glow;

        // The ship it is part of, a physics::ShipSpace, or null.
        entt::entity ship = entt::null;
    };

    // A ship's frame, in which her parts hold still.
    struct RenderShip
    {
        entt::entity entity = entt::null;
        f64vec3      position{0.0};                  // world
        f64quat      rotation{1.0, 0.0, 0.0, 0.0};   // into the world
    };

    struct RenderLight
    {
        f64vec3 position{0.0};                 // world
        f64vec3 direction{0.0, 0.0, -1.0};     // world, unit; the entity's -Z
        Light   light;
    };

    // A plume that burns, and the colour of its Light.
    struct RenderPlume
    {
        f64vec3 position{0.0};              // world
        f64vec3 direction{0.0, 0.0, -1.0};  // world, unit: where it blows
        f32vec3 colour{1.0f};
        Plume   plume;
    };

    // The scene's sensor camera, which every view screen (RenderObject::
    // screen) shows. The renderer works out how wide it looks from the
    // screens.
    struct SensorFeed
    {
        f64vec3 position{0.0};                  // world
        f64quat rotation{1.0, 0.0, 0.0, 0.0};   // world, its frame: +Z ahead, +Y up, +X left
        Camera  lens;                           // its fov is not read

        // The flown ship's, world, m/s, for the symbols on the screens.
        // Nullopt, and no symbols, when the ship is not one that flies.
        optional<f64vec3> velocity;
    };

    // Everything the renderer reads of a scene in one frame. An object's
    // index is its GPU object slot, a light's its GPU light slot, for this
    // frame only.
    struct RenderList
    {
        CameraView           camera;
        vector<RenderObject> objects;
        vector<RenderLight>  lights;
        vector<RenderPlume>  plumes;   // config::kMaxPlumes at most
        vector<RenderShip>   ships;

        // At the camera: the brightest star, and the nearest body's
        // environment. Nullopt when the scene has none, and then nothing
        // lights the frame from outside it.
        optional<Starlight>    star;
        optional<Surroundings> surroundings;

        // How much of that environment lights what is outdoors: 1 near the
        // body, 0 far over it. The rest is the planet's own light, whose
        // radiance has its share taken already; nullopt when that is nothing.
        f32                   ambient_share = 1.0f;
        optional<Planetlight> planet;

        // The atmosphere the camera sees, if any.
        optional<AtmosphereView> atmosphere;

        // Nullopt without a sensor.
        optional<SensorFeed> sensor;
    };

    // Replaces `list` with the scene's active camera, what lights it from
    // outside, and its Renderables and Lights, in registry order, capped at config::kMaxObjects and
    // kMaxLights: the excess is dropped, and logged once. A scene without a
    // usable camera keeps the last one, logged once. Reads WorldTransform,
    // so call it after Scene::update. Reuse one list, and its storage is
    // reused too.
    void extract(Scene const& scene, AssetManager const& assets, RenderList& list);
}
