#pragma once

#include "assets/model.hpp"
#include "render/camera.hpp"
#include "render/components.hpp"
#include "render/instrument_atlas.hpp"
#include "world/bodies.hpp"
#include "world/orbits.hpp"
#include "world/transform.hpp"

#include <memory>
#include <unordered_map>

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

        // Its place among the models of its ship, from which its colliders and
        // physics shapes get theirs (physics::StaticCollider::order). An attachment's or a
        // marker's comes from this and the node it is at.
        u64 order = 0;

        // Its screens (ModelNode::screen) that are displays, and the region of
        // the instruments' image each shows. `size` is what the ship's file
        // says it measures, metres, checked against the mesh. A model an
        // attachment or a marker brings has its own.
        struct Display
        {
            string              name;
            string              screen;
            instruments::Region region;
            f32vec2             size{0.0f};
            u32                 index     = 0;       // among Scene::displays
            bool                touchable = false;   // by the player at this computer
        };
        vector<Display> displays;

        // Its view dome's place among those of the ship that can be switched
        // off (DomePower); none for one that cannot. Likewise its own.
        optional<u32> dome;

        // Its materials that glow by how hot they are (Glow), by their names in
        // its file. With `marker`, the name of a node that is one, the material
        // is in the model that goes there, and only there. An attachment
        // brings none.
        struct HotMaterial
        {
            string material;
            string marker;
            u32    index     = 0;      // among the ship's
            f32    luminance = 1.0f;   // Glow's
        };
        vector<HotMaterial> glows;

        // Its nodes that the game moves (MovingPart), by their names. With
        // `carrier`, the name of another node that one goes along with, a child
        // of the same parent and itself among these.
        struct Move
        {
            string part;
            string carrier;
            u32    index = 0;   // among the ship's
        };
        vector<Move> moves;

        // It is the seat of the pilot at this computer: their eyes go where its
        // view dome does.
        bool pilots = false;

        // Further models spawned at named nodes of this one, at its scale
        // and luminance: a placement node carrying no geometry of its own,
        // such as a ship's seat.
        struct Attachment
        {
            string          node;
            ModelHandle     model;
            Collision       collision = Collision::None;
            vector<Display> displays;
            optional<u32>   dome;
            vector<Move>    moves  = {};
            bool            pilots = false;
        };
        vector<Attachment> attachments;

        // A node that is a marker (ModelNode::asset) gets its model spawned
        // there without being asked, colliding and lit as this one, unless an
        // attachment above names the node: that goes there instead. These are
        // the models this one is inside of by such markers, so that one that
        // leads back to itself ends.
        vector<ModelHandle> inside;
    };

    // A planet or a moon for a game to put in the scene: a sphere of one colour,
    // with no terrain, so nothing is meshed, baked or waited for.
    struct BodyPlan
    {
        // What it goes round, by how many stars and bodies were added before that.
        struct Path
        {
            i32         around = 0;
            KeplerOrbit orbit;
            f64         reach = 0.0;   // Primary's
        };

        f64vec3              position{0.0};   // of one that stands still
        optional<Path>       path;
        f64                  radius          = 0.0;
        f64                  surface_gravity = 0.0;
        f32vec3              colour{0.0f};   // sRGB
        f32                  roughness = 1.0f;
        f32                  sky_fill  = 0.0f;
        u32                  segments  = 48;   // of its mesh, around
        optional<Atmosphere> atmosphere;
    };

    // A ship likewise. Its frame has +Y toward the bow, and its models' too.
    struct ShipPlan
    {
        struct Model
        {
            string                file;
            f64vec3               position{0.0};
            bool                  indoors   = false;
            ModelSpawn::Collision collision = ModelSpawn::Collision::None;

            // Attached at a node of an earlier model, which is attached to
            // none; `position` and `indoors` are then that one's.
            optional<size_t> on;
            string           node;
        };

        // A point light in its frame, without a shadow.
        struct Lamp
        {
            f64vec3 position{0.0};
            f32vec3 colour{1.0f};      // linear
            f32     intensity = 1.0f;  // candela
            f32     radius    = 5.0f;  // metres it reaches
            bool    indoors   = false; // lights only what is, and otherwise only what is not
        };

        // A screen of one of its models that shows pages.
        struct Display
        {
            string  name;
            size_t  model = 0;     // into `models`
            string  screen;        // ModelNode::screen there
            f32vec2 size{0.0f};    // metres, across and up
        };

        u32     id      = 0;       // from 1
        bool    players = false;   // it belongs to the player at this computer
        bool    flown   = false;   // by physics::ShipFlight
        i32     around = -1;       // the star or body it is placed from, as BodyPlan::Path's; -1 for the world
        f64vec3 position{0.0};
        f64quat rotation{1.0, 0.0, 0.0, 0.0};
        f64vec3 velocity{0.0};   // about the same, m/s
        f64vec3 spin{0.0};       // its own frame, rad/s
        f64     mass      = 0.0;
        f32     luminance = 1.0f;   // cd/m^2 of an emissive factor of 1

        vector<Model> models;

        // In its frame: a camera's pose, and Scene::sensor's.
        optional<Transform> pilot_eye;
        optional<Transform> sensor;

        vector<Lamp>    lights;
        vector<Display> displays;

        // The models with a view dome that can be switched off, and the one
        // that is the pilot's seat, whose displays they can touch.
        vector<size_t>   domes;
        optional<size_t> pilot_model;

        // Materials that glow by how hot they are, each in a model that is not
        // on another.
        struct HotMaterial
        {
            size_t model = 0;          // into `models`
            string material;           // its name in that model's file
            string marker;             // ModelSpawn::HotMaterial's, or empty
            f32    luminance = 1.0f;   // Glow's
        };
        vector<HotMaterial> glows;

        // Parts that move, ModelSpawn::Move's.
        struct Move
        {
            size_t model = 0;   // into `models`
            string part;
            string carrier;     // or empty
        };
        vector<Move> moves = {};

        // What its engines blow out, in its frame: Plume's.
        struct Exhaust
        {
            f64vec3 position{0.0};
            f64vec3 along{0.0, -1.0, 0.0};   // any length but 0
            f32     radius    = 1.0f;
            f32     length    = 10.0f;
            f32     luminance = 1.0f;
            f32     light     = 0.0f;
        };
        vector<Exhaust> plumes = {};
    };

    class Scene
    {
    public:
        // Nothing but the unit meshes: what there is in space is the game's to
        // add. The camera rides with the player's ship, at the pilot's eyes,
        // and the scene's frame is the ship's at the start.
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

        // What a game puts in the scene, once it is built. begin_game() takes
        // away what the game before added, its models' nodes with it; assets
        // stay loaded. Then whatever there is to add, and finish_game(), which
        // places the camera in space. Before the physics takes the scene in.
        void begin_game();
        // A star pulls by `surface_gravity` at `radius`, and has neither
        // otherwise. What is added may go round, or be placed from, any star or
        // body before it.
        void add_star(f64vec3 const& position, Star const& star, f64 radius, f64 surface_gravity);
        void add_body(AssetManager& assets, BodyPlan const& plan);
        void add_ship(AssetManager& assets, ShipPlan const& plan);
        void finish_game();

        // A model to look at, `position` in the scene's frame and upright in
        // it, which nothing collides with. It goes with the game, as what the
        // game added does. `indoors` as ModelSpawn's.
        void add_model(AssetManager& assets, string const& file, f64vec3 const& position, bool indoors);

        // A lamp likewise: a spot at `position` facing `target`, in the scene's
        // frame, that casts shadows however far the camera is. `colour` is
        // sRGB, `intensity` candela, `angle` degrees from the axis to the edge.
        void add_spot(f64vec3 const& position, f64vec3 const& target, f32vec3 const& colour, f32 intensity,
                      f64 angle, f32 radius);

        // Whether there is ground to stand on, and where on it a place in the
        // scene's frame is in the world, upright: y is over the ground there.
        bool                has_ground() const { return ground_ != nullptr; }
        optional<Transform> on_ground(f64vec3 const& place) const;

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

        // A model's nodes are still to be spawned, it or a model on it.
        bool spawning() const;

        // The frame the scene is laid out in: its origin, in the world, is the
        // middle of the floor, and its rotation takes +Y to the floor's up.
        // Objects are also stood on the ground under their own positions,
        // which matters only past the floor's edge.
        f64vec3 origin() const { return origin_; }
        f64quat rotation() const { return rotation_; }
        f64vec3 to_world(f64vec3 const& local) const { return origin_ + rotation_ * local; }

        // What that frame hangs from, for the Transform of what is placed by it:
        // in space the body her start is over, and null for the world.
        entt::entity frame() const { return frame_; }

        // Every WorldTransform from the Transforms as they are. In space the
        // player's ship is where the world's zero is, so that she is drawn in
        // small numbers wherever she flies.
        void compose();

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

        // The root of the ship the player at this computer is aboard, null with
        // none, and where its pilot's eyes are, a child of it facing the way
        // the seat does.
        entt::entity ship = entt::null;
        Transform    pilot_eye;

        // Its ShipPlan::id, 0 with no ship, and those of its displays there was
        // room for in the instruments' image, in the plan's order. No other
        // ship's are drawn.
        struct Display
        {
            string              name;
            instruments::Region region;
        };
        u32             ship_id = 0;
        vector<Display> displays;

        // How many of its domes can be switched off.
        u32 domes = 0;

        // Which of `displays` and of those domes have power, in their order.
        // Each does until this says otherwise.
        void set_lit(span<u8 const> displays_lit, span<u8 const> domes_lit);

        // How many of its materials glow, and how hot each is: Glow::kelvin, in
        // their order. Cold until this says otherwise.
        u32  glows = 0;
        void set_glows(span<f32vec4 const> kelvin);

        // How many of its parts move, and where each is: metres or degrees from
        // how it was modelled, in their order. Not before every model is in, since
        // the physics takes its shapes from them as they were modelled. Where the
        // pilot's seat takes them, `pilot_eye` goes. Drawn from the next update.
        u32  moves = 0;
        void set_moves(span<f32 const> values);

        // Where an entity that hangs from the player's ship is in its frame, by
        // the Transforms between them.
        Transform in_ship(entt::entity entity) const;

        // How many plumes it has, and how each is: Plume's strength, neon and
        // pulses, in their order. None burns until this says otherwise.
        u32  plumes = 0;
        void set_plumes(span<f32vec3 const> states);

        // What is wrong with a display, a glow or a move the game gave that ship, the first such
        // thing, or empty. A mod's mistake, for which the game is to stop. Some
        // only show in update(), once a model has loaded.
        string mistake;

        // The camera's pose as the scene, or the game in it, began.
        Transform start_camera;

        // Exposure as EV100: the fixed value when auto-exposure is off, and
        // where it starts when on. The scene is lit by a real-magnitude sun,
        // so it is set for daylight.
        f32 ev100 = 14.0f;

        // Off, no Light is lit, for seeing what the rest gives.
        bool lamps = true;

        // The procedural unit meshes and a crate's material, for what is
        // spawned after the scene is built.
        MeshHandle     cube_mesh;
        MeshHandle     sphere_mesh;
        MaterialHandle crate_material;

    private:
        // An empty scene and the unit meshes, for either builder.
        void begin(AssetManager& assets);

        // The field's; in space they are the game's. `sun_direction` is from
        // the Earth, unit.
        entt::entity add_moon(f64vec3 const& earth_centre, f64vec3 const& sun_direction);
        void         add_sun(f64vec3 const& direction);

        // A mesh at `position` in the scene's frame, flat material.
        entt::entity add(MeshHandle mesh, f64vec3 position, f64vec3 scale, f32vec3 albedo_srgb,
                         f32 roughness, f32 metallic, f32vec3 emissive = f32vec3{0.0f});

        // Every factor 1, so the maps are the material. Metalness comes from
        // the map too: a set without one is a dielectric.
        entt::entity add(MeshHandle mesh, f64vec3 position, f64vec3 scale, MaterialHandle material);

        // Keeps the first, and logs each.
        void note_mistake(string const& what);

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

        // The entity of a star or body by its place among them, null for -1.
        entt::entity primary_at(i32 index) const;

        f64vec3      origin_{0.0};
        f64quat      rotation_{1.0, 0.0, 0.0, 0.0};
        entt::entity frame_ = entt::null;

        // The game's stars and bodies, as they were added.
        vector<entt::entity> primaries_;

        // The Earth's ground at the finest LOD, and the middle of the floor,
        // in the Earth's frame: what grounded() stands things on.
        std::shared_ptr<terrain::GroundProbe const> ground_;
        f64vec3                                     ground_origin_{0.0};
        optional<f64>                               assembly_lift_;

        // The roots of what the game added, and the spheres its bodies are
        // drawn as, by segments.
        vector<entt::entity>               made_;

        // The view dome of the pilot's seat, null without one, and where it and
        // the pilot's eyes are in the ship as modelled.
        entt::entity eye_mount_ = entt::null;
        Transform    mount_rest_;
        Transform    eye_rest_;

        // The scene clock at the last update, for what runs on by it.
        optional<f64> last_seconds_;

        std::unordered_map<u32, MeshHandle> spheres_;
    };
}
