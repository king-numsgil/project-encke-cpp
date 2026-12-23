#pragma once

#include "assets/model.hpp"
#include "render/camera.hpp"
#include "render/components.hpp"
#include "world/bodies.hpp"
#include "world/transform.hpp"

namespace encke
{
    // All world-space quantities are f64 and never leave the CPU as such; see
    // render/camera.hpp for why.

    inline constexpr f64 kEarthRadius       = 6'371'000.0;
    inline constexpr f64 kMoonRadius        = 1'737'400.0;
    inline constexpr f64 kEarthMoonDistance = 384'400'000.0;
    inline constexpr f64 kAstronomicalUnit  = 149'597'870'700.0;

    class AssetManager;

    namespace terrain
    {
        class GroundProbe;
    }

    // Turns an entity about `axis`, in the frame `base` turns its parent's
    // into, at `rate` rad/s. It replaces the Transform's rotation outright:
    // the angle is rate times the scene clock, from `base` at zero.
    struct Spin
    {
        f64     rate = 0.0;
        f64vec3 axis{0.0, 1.0, 0.0};
        f64quat base{1.0, 0.0, 0.0, 0.0};
    };

    // On a model's root entity until the model is Ready and its nodes have
    // been spawned under it; Scene::update does that and removes this. Scale
    // is not inherited, so the model's is folded into every node's offset and
    // size then.
    struct ModelSpawn
    {
        ModelHandle model;

        // Uniform. With `fit`, worked out instead so the model's widest
        // extent measures `fit` metres.
        f64           scale = 1.0;
        optional<f64> fit;

        // Lifts the model so its lowest point, along the root's +Y, sits at
        // the root: the root is then where it stands.
        bool rest_on_root = false;

        // cd/m^2 for an emissive factor of 1.
        f32 luminance = 1.0f;

        // How its parts collide: not at all, as their own triangles, or each
        // as the convex hull of its vertices, a simplified stand-in. Every
        // collider is static.
        enum class Collision : u8
        {
            None,
            Mesh,
            Hulls,
        };
        Collision collision = Collision::None;

        // Nodes left without colliders, with everything under them: those
        // whose names start with one of these. As meshes, moving parts
        // (ModelNode::moving) are left out as well; as hulls they are not,
        // since a hull stands in for the whole assembly.
        vector<string> no_collision;

        // A ship with a physics::ShipSpace whose space the colliders are
        // fixed in, and whether they collide in the world's as well: a
        // ship's hull is both, its decks only its own. Attachments inherit
        // both.
        entt::entity collision_space  = entt::null;
        bool         collide_in_world = true;

        // The ship its physics shape nodes (NodeShape: never drawn) belong
        // to: those named `VOL_` become pieces of its volume, the rest pieces
        // of its hull. With none, shape nodes are left out. Attachments
        // inherit it.
        entt::entity shapes_ship = entt::null;

        // Its parts are Indoors: no light from outside. Attachments inherit
        // it.
        bool indoors = false;

        // Further models spawned at named nodes of this one, at its scale
        // and luminance: a placement node carrying no geometry of its own,
        // such as a ship's seat.
        struct Attachment
        {
            string      node;
            ModelHandle model;
            Collision   collision = Collision::None;
        };
        vector<Attachment> attachments;
    };

    // The scenes there are to build, chosen at startup.
    enum class SceneKind : u32
    {
        Field = 0,   // build_test_planet: the terrain, on foot
        Space = 1,   // build_space: the ship over a plain Earth, in its seat
    };

    class Scene
    {
    public:
        // The torchship at rest 400 km over an Earth that is a plain sphere
        // under its air, with no terrain, so nothing is meshed, baked or
        // waited for. Nothing pulls on it: it stays until flown
        // (physics::ShipFlight). The scene's frame is the ship's at the
        // start. The camera rides with the ship, at the pilot's eyes.
        void build_space(AssetManager& assets);

        // An Earth-sized planet with a level floor cut and filled into its
        // ground 930 km from the north pole, strewn with boxes, spheres and
        // pillars, lit by a Sun low on the horizon and a handful of spot and
        // point lights, with a quarter Moon in the sky at its real distance,
        // and the glTF sample helmet on a table. Places the camera at the
        // edge of the field. Built far from the world origin on purpose, so
        // any regression in camera-relative rendering shows up as visible
        // jitter.
        //
        // Asks `assets` for the meshes and materials it uses; they stream in
        // while it draws. The Earth is a terrain::PlanetTerrain body for
        // terrain::TerrainOctree to mesh. The objects are stood on its ground
        // as `terrain_lod`, the finest the octree meshes, has it.
        void build_test_planet(AssetManager& assets, u32 terrain_lod);

        // A root entity for `spawn.model`, at `position` (world) with
        // `orientation`, returned at once so it can be placed and parented
        // while the model loads. Its nodes appear under it in the update
        // after the model is Ready: an entity per node, parented as in the
        // file, and a child per part of a node's mesh carrying a Renderable.
        // If the model fails, the root stays empty.
        entt::entity spawn(f64vec3 const& position, f64quat const& orientation,
                           ModelSpawn const& spawn);

        // Spawns the nodes of models that became Ready, advances animation
        // to `seconds` on the scene clock, then composes every
        // WorldTransform. Read world transforms after this.
        void update(f64 seconds, AssetManager const& assets);

        // The frame the scene is laid out in: its origin, in the world, is the
        // middle of the floor, and its rotation takes +Y to the floor's up.
        // Objects are also stood on the ground under their own positions,
        // which matters only past the floor's edge.
        f64vec3 origin() const { return origin_; }
        f64quat rotation() const { return rotation_; }
        f64vec3 to_world(f64vec3 const& local) const { return origin_ + rotation_ * local; }

        // Every object, light, camera, star and body is an entity: a
        // Transform, plus a Renderable or a Light (render/components.hpp), a
        // Camera (render/camera.hpp), or a Star or a Body
        // (world/bodies.hpp).
        entt::registry registry;

        // The camera the frame is drawn from: an entity with a Transform and
        // a Camera. Anything that moves it does so through its Transform,
        // before update() composes world transforms, or it draws a frame
        // late.
        entt::entity camera = entt::null;

        // The sensor camera view screens (ViewScreen) show: an entity with a
        // Transform and a Camera, of which its pose and near plane are read.
        // Its +Z is what a screen shows straight ahead, its +Y up. How wide
        // it looks comes from the screen it feeds, the one nearest the
        // camera. Null with none.
        entt::entity sensor = entt::null;

        // The torchship's root, and where its pilot's eyes are, a child of
        // it facing the way the seat does.
        entt::entity ship = entt::null;
        Transform    pilot_eye;

        // Exposure as EV100: the fixed value when auto-exposure is off, and
        // where it starts when on. The scene is lit by a real-magnitude sun,
        // so it is set for daylight.
        f32 ev100 = 14.0f;

        // The procedural unit meshes and a crate's material, for what is
        // spawned after the scene is built.
        MeshHandle     cube_mesh;
        MeshHandle     sphere_mesh;
        MaterialHandle crate_material;

    private:
        // An empty scene and the unit meshes, for either builder.
        void begin(AssetManager& assets);

        // What both scenes have. add_torchship sets `ship`, `sensor` and
        // `pilot_eye`; `sun_direction` is from the Earth, unit.
        entt::entity add_moon(f64vec3 const& earth_centre, f64vec3 const& sun_direction);
        void         add_sun(f64vec3 const& direction);
        void add_torchship(AssetManager& assets, f64vec3 const& position, f64quat const& orientation);

        // A mesh at `position` in the scene's frame, flat material.
        entt::entity add(MeshHandle mesh, f64vec3 position, f64vec3 scale, f32vec3 albedo_srgb,
                         f32 roughness, f32 metallic, f32vec3 emissive = f32vec3{0.0f});

        // Every factor 1, so the maps are the material. Metalness comes from
        // the map too: a set without one is a dielectric.
        entt::entity add(MeshHandle mesh, f64vec3 position, f64vec3 scale, MaterialHandle material);

        // The nodes of `model` under `root`, as `spawn` asks.
        void instantiate(entt::entity root, Model const& model, ModelSpawn const& spawn);

        // `position`, in the scene's frame, raised or lowered so what was on
        // the level ground at y = 0 stands on the terrain mesh under its x and z,
        // or by assembly_lift_ while one is being built. Unchanged where
        // there is no mesh to stand on.
        f64vec3 grounded(f64vec3 const& position) const;

        // How far the ground under (x, z) is above the origin's; 0 with no
        // mesh there.
        f64 ground_lift(f64 x, f64 z) const;

        // The lowest ground_lift under an assembly's supports. Every part of
        // it takes this one offset, so it stays in one piece; on sloping
        // ground its high side sinks a little rather than anything floating.
        f64 lowest_lift(std::initializer_list<f64vec2> supports) const;

        // A light at `position` relative to `parent`'s frame, facing
        // `direction` in that frame.
        entt::entity add_light(entt::entity parent, f64vec3 position, f64vec3 direction,
                               Light const& light);

        f64vec3 origin_{0.0};
        f64quat rotation_{1.0, 0.0, 0.0, 0.0};

        // The Earth's ground at the finest LOD, and the middle of the floor,
        // in the Earth's frame: what grounded() stands things on.
        std::shared_ptr<terrain::GroundProbe const> ground_;
        f64vec3                                     ground_origin_{0.0};
        optional<f64>                               assembly_lift_;
    };
}
