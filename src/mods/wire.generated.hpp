#pragma once

// Written by managed/WireGen from managed/wire.json. Change that instead.

#include "core/types.hpp"

namespace encke::mods::wire
{
    // A hash of everything below but its comments: two builds with the same one agree on it all.
    inline constexpr u64 kVersion = 0x9ac294cc0be55489;

    struct BootstrapArguments;
    struct DisplayInfo;
    struct StarSpawn;
    struct AtmosphereSpawn;
    struct OrbitSpawn;
    struct BodySpawn;
    struct ShipModel;
    struct ShipLight;
    struct ShipDisplay;
    struct ShipDome;
    struct ShipGlow;
    struct ShipMove;
    struct ShipPlume;
    struct Viewpoint;
    struct ShipSpawn;
    struct GroundPose;
    struct ShipData;
    struct ShipStep;
    struct SimStep;
    struct SaveInfo;
    struct SaveList;
    struct ActionName;
    struct ActionValue;
    struct ClientInput;
    struct DrawCommand;
    struct DisplayFrame;
    struct ClientFrame;
    struct EngineApi;
    struct ManagedApi;

    // How serious a log line is.
    enum class LogLevel : i32
    {
        // What happened, for whoever reads the log.
        Info = 0,
        // Something is off, and the game carries on.
        Warn = 1,
        // Something failed.
        Error = 2,
    };

    // What a DrawCommand draws.
    enum class DrawKind : i32
    {
        // From x0, y0 to x1, y1, size wide.
        Line = 0,
        // Filled, x0, y0 its top left and x1, y1 its bottom right.
        Rectangle = 1,
        // A rectangle's edge, size wide, all of it inside.
        Outline = 2,
        // About x0, y0, of radius x1, size wide, from one angle to another.
        Arc = 3,
        // One line, size high, its top at y0 and x0 where align says.
        Text = 4,
        // A picture, stretched over the rectangle x0, y0 to x1, y1, and multiplied by colour.
        Image = 5,
        // Draws nothing: what follows shows only in the rectangle x0, y0 to x1, y1, until the next
        // of these.
        Clip = 6,
    };

    // Which part of a line of text its x is.
    enum class TextAlign : i32
    {
        // Its left end.
        Left = 0,
        // Its middle.
        Centre = 1,
        // Its right end.
        Right = 2,
    };

    // How the drawn parts of a ship's model collide, as ModelSpawn::Collision.
    enum class ColliderKind : i32
    {
        // Not at all; the physics shapes in its file still count.
        None = 0,
        // Each as its own triangles, moving parts left out.
        Triangles = 1,
        // Each as its convex hull.
        Hulls = 2,
    };

    // What the engine hands to ModHost's Bootstrap, the one method it looks up by name.
    struct BootstrapArguments
    {
        // kVersion as the engine was built with it. First, and checked before anything after it is
        // read.
        u64 version;
        // Copied; it need not outlive the call.
        EngineApi const* engine;
        // Filled in before any mod is loaded, even if loading one then fails.
        ManagedApi* managed;
        // The folder with a folder for each mod. UTF-8, not terminated; read during the call.
        char const* mods_path;
        // In bytes.
        i32 mods_path_length;
    };
    static_assert(sizeof(BootstrapArguments) == 40);
    static_assert(offsetof(BootstrapArguments, version) == 0);
    static_assert(offsetof(BootstrapArguments, engine) == 8);
    static_assert(offsetof(BootstrapArguments, managed) == 16);
    static_assert(offsetof(BootstrapArguments, mods_path) == 24);
    static_assert(offsetof(BootstrapArguments, mods_path_length) == 32);

    // A display that the engine has a place to draw.
    struct DisplayInfo
    {
        // Its ShipDisplay's, such as pilot_mfd_centre. Not terminated; read during the call.
        char const* name;
        // In bytes.
        i32 name_length;
        // In a display's units, of which it is 512 high whatever its resolution.
        f32 width;
        // In the same units: 512.
        f32 height;
        // Texels to a unit, for how wide its text comes out.
        f32 scale;
    };
    static_assert(sizeof(DisplayInfo) == 24);
    static_assert(offsetof(DisplayInfo, name) == 0);
    static_assert(offsetof(DisplayInfo, name_length) == 8);
    static_assert(offsetof(DisplayInfo, width) == 12);
    static_assert(offsetof(DisplayInfo, height) == 16);
    static_assert(offsetof(DisplayInfo, scale) == 20);

    // A star to put in the world: light, and nothing drawn.
    struct StarSpawn
    {
        // Metres, in the world's frame, as are the two after.
        f64 x;
        // See x.
        f64 y;
        // See x.
        f64 z;
        // Metres; for its pull only.
        f64 radius;
        // m/s^2 at the radius; 0 pulls on nothing.
        f64 surface_gravity;
        // Candela.
        f64 luminous_intensity;
        // Of its light, linear.
        f32 red;
        // See red.
        f32 green;
        // See red.
        f32 blue;
    };
    static_assert(sizeof(StarSpawn) == 64);
    static_assert(offsetof(StarSpawn, x) == 0);
    static_assert(offsetof(StarSpawn, y) == 8);
    static_assert(offsetof(StarSpawn, z) == 16);
    static_assert(offsetof(StarSpawn, radius) == 24);
    static_assert(offsetof(StarSpawn, surface_gravity) == 32);
    static_assert(offsetof(StarSpawn, luminous_intensity) == 40);
    static_assert(offsetof(StarSpawn, red) == 48);
    static_assert(offsetof(StarSpawn, green) == 52);
    static_assert(offsetof(StarSpawn, blue) == 56);

    // The air over a body, as Atmosphere in src/world/bodies.hpp. Metres, and coefficients per
    // metre.
    struct AtmosphereSpawn
    {
        // Its top, over the body's radius.
        f64 height;
        // Rayleigh scattering at the ground.
        f32 rayleigh_red;
        // See rayleigh_red.
        f32 rayleigh_green;
        // See rayleigh_red.
        f32 rayleigh_blue;
        // Up which it falls to 1/e.
        f32 rayleigh_scale_height;
        // Mie scattering at the ground, every colour alike.
        f32 mie_scattering;
        // Mie absorption, likewise.
        f32 mie_absorption;
        // Up which both fall to 1/e.
        f32 mie_scale_height;
        // How far forward it scatters, -1 to 1.
        f32 mie_g;
        // Ozone absorption at its peak.
        f32 ozone_red;
        // See ozone_red.
        f32 ozone_green;
        // See ozone_red.
        f32 ozone_blue;
        // The altitude of the most ozone.
        f32 ozone_peak;
        // The base of the tent it falls off in.
        f32 ozone_width;
    };
    static_assert(sizeof(AtmosphereSpawn) == 64);
    static_assert(offsetof(AtmosphereSpawn, height) == 0);
    static_assert(offsetof(AtmosphereSpawn, rayleigh_red) == 8);
    static_assert(offsetof(AtmosphereSpawn, rayleigh_green) == 12);
    static_assert(offsetof(AtmosphereSpawn, rayleigh_blue) == 16);
    static_assert(offsetof(AtmosphereSpawn, rayleigh_scale_height) == 20);
    static_assert(offsetof(AtmosphereSpawn, mie_scattering) == 24);
    static_assert(offsetof(AtmosphereSpawn, mie_absorption) == 28);
    static_assert(offsetof(AtmosphereSpawn, mie_scale_height) == 32);
    static_assert(offsetof(AtmosphereSpawn, mie_g) == 36);
    static_assert(offsetof(AtmosphereSpawn, ozone_red) == 40);
    static_assert(offsetof(AtmosphereSpawn, ozone_green) == 44);
    static_assert(offsetof(AtmosphereSpawn, ozone_blue) == 48);
    static_assert(offsetof(AtmosphereSpawn, ozone_peak) == 52);
    static_assert(offsetof(AtmosphereSpawn, ozone_width) == 56);

    // The ellipse a body goes round, as KeplerOrbit in src/world/orbits.hpp.
    struct OrbitSpawn
    {
        // Metres.
        f64 half_axis;
        // 0 to under 1.
        f64 eccentricity;
        // Toward its lowest point, unit, in the world's axes, as are the two after.
        f64 lowest_x;
        // See lowest_x.
        f64 lowest_y;
        // See lowest_x.
        f64 lowest_z;
        // A quarter further round, unit, likewise.
        f64 onward_x;
        // See onward_x.
        f64 onward_y;
        // See onward_x.
        f64 onward_z;
        // Its mean anomaly as this game begins, radians.
        f64 mean;
        // What that grows by, radians a second.
        f64 rate;
        // Of the body's sphere of influence, metres from its centre.
        f64 reach;
        // What it goes round: the place of a star or a body among all that were added, from 0.
        i32 around;
    };
    static_assert(sizeof(OrbitSpawn) == 96);
    static_assert(offsetof(OrbitSpawn, half_axis) == 0);
    static_assert(offsetof(OrbitSpawn, eccentricity) == 8);
    static_assert(offsetof(OrbitSpawn, lowest_x) == 16);
    static_assert(offsetof(OrbitSpawn, lowest_y) == 24);
    static_assert(offsetof(OrbitSpawn, lowest_z) == 32);
    static_assert(offsetof(OrbitSpawn, onward_x) == 40);
    static_assert(offsetof(OrbitSpawn, onward_y) == 48);
    static_assert(offsetof(OrbitSpawn, onward_z) == 56);
    static_assert(offsetof(OrbitSpawn, mean) == 64);
    static_assert(offsetof(OrbitSpawn, rate) == 72);
    static_assert(offsetof(OrbitSpawn, reach) == 80);
    static_assert(offsetof(OrbitSpawn, around) == 88);

    // A planet or moon to put in the world: a sphere of one colour.
    struct BodySpawn
    {
        // Its centre, if it has no orbit: metres, in the world's frame, as are the two after.
        f64 x;
        // See x.
        f64 y;
        // See x.
        f64 z;
        // Metres.
        f64 radius;
        // m/s^2 at the radius; 0 pulls on nothing.
        f64 surface_gravity;
        // sRGB, 0 to 1.
        f32 red;
        // See red.
        f32 green;
        // See red.
        f32 blue;
        // 0 to 1.
        f32 roughness;
        // Body::sky_fill.
        f32 sky_fill;
        // Of its mesh, around; half as many from pole to pole.
        i32 segments;
        // Its air, or null.
        AtmosphereSpawn const* atmosphere;
        // What it goes round, or null for one that stands still.
        OrbitSpawn const* orbit;
    };
    static_assert(sizeof(BodySpawn) == 80);
    static_assert(offsetof(BodySpawn, x) == 0);
    static_assert(offsetof(BodySpawn, y) == 8);
    static_assert(offsetof(BodySpawn, z) == 16);
    static_assert(offsetof(BodySpawn, radius) == 24);
    static_assert(offsetof(BodySpawn, surface_gravity) == 32);
    static_assert(offsetof(BodySpawn, red) == 40);
    static_assert(offsetof(BodySpawn, green) == 44);
    static_assert(offsetof(BodySpawn, blue) == 48);
    static_assert(offsetof(BodySpawn, roughness) == 52);
    static_assert(offsetof(BodySpawn, sky_fill) == 56);
    static_assert(offsetof(BodySpawn, segments) == 60);
    static_assert(offsetof(BodySpawn, atmosphere) == 64);
    static_assert(offsetof(BodySpawn, orbit) == 72);

    // One glTF file a ship is made from.
    struct ShipModel
    {
        // Its absolute path. Not terminated; read during the call.
        char const* file;
        // In bytes.
        i32 file_length;
        // The model it is attached to, an earlier one of the list that is attached to none itself,
        // or -1 for the ship.
        i32 on;
        // The node of that model it goes at. Unused for the ship.
        char const* node;
        // In bytes.
        i32 node_length;
        // For what is aboard.
        ColliderKind collider;
        // Inside the hull, where no light from outside reaches it. One attached to another goes by
        // that one's.
        bool indoors;
        // Where its origin goes in the ship's frame, metres. Unused for an attached one.
        f64 x;
        // See x.
        f64 y;
        // See x.
        f64 z;
    };
    static_assert(sizeof(ShipModel) == 64);
    static_assert(offsetof(ShipModel, file) == 0);
    static_assert(offsetof(ShipModel, file_length) == 8);
    static_assert(offsetof(ShipModel, on) == 12);
    static_assert(offsetof(ShipModel, node) == 16);
    static_assert(offsetof(ShipModel, node_length) == 24);
    static_assert(offsetof(ShipModel, collider) == 28);
    static_assert(offsetof(ShipModel, indoors) == 32);
    static_assert(offsetof(ShipModel, x) == 40);
    static_assert(offsetof(ShipModel, y) == 48);
    static_assert(offsetof(ShipModel, z) == 56);

    // A lamp fixed to a ship, shining every way. Nothing is drawn where it is, and it casts no
    // shadow.
    struct ShipLight
    {
        // Where, in the ship's frame, metres.
        f64 x;
        // See x.
        f64 y;
        // See x.
        f64 z;
        // Of its light, linear.
        f32 red;
        // See red.
        f32 green;
        // See red.
        f32 blue;
        // Candela.
        f32 intensity;
        // Metres past which it lights nothing.
        f32 radius;
        // It lights only models that are indoors, and otherwise only those that are not.
        bool indoors;
    };
    static_assert(sizeof(ShipLight) == 48);
    static_assert(offsetof(ShipLight, x) == 0);
    static_assert(offsetof(ShipLight, y) == 8);
    static_assert(offsetof(ShipLight, z) == 16);
    static_assert(offsetof(ShipLight, red) == 24);
    static_assert(offsetof(ShipLight, green) == 28);
    static_assert(offsetof(ShipLight, blue) == 32);
    static_assert(offsetof(ShipLight, intensity) == 36);
    static_assert(offsetof(ShipLight, radius) == 40);
    static_assert(offsetof(ShipLight, indoors) == 44);

    // A display of a ship: a flat screen of one of its models, which shows pages.
    struct ShipDisplay
    {
        // Its own among the ship's, such as pilot_mfd_centre. Not terminated; read during the call.
        char const* name;
        // In bytes.
        i32 name_length;
        // Which of the ship's models it is in, by its place in the list.
        i32 model;
        // The screen that a node of that model names, such as seat_centre. As name.
        char const* screen;
        // In bytes.
        i32 screen_length;
        // Metres.
        f32 width;
        // Metres.
        f32 height;
    };
    static_assert(sizeof(ShipDisplay) == 40);
    static_assert(offsetof(ShipDisplay, name) == 0);
    static_assert(offsetof(ShipDisplay, name_length) == 8);
    static_assert(offsetof(ShipDisplay, model) == 12);
    static_assert(offsetof(ShipDisplay, screen) == 16);
    static_assert(offsetof(ShipDisplay, screen_length) == 24);
    static_assert(offsetof(ShipDisplay, width) == 28);
    static_assert(offsetof(ShipDisplay, height) == 32);

    // A view dome of a ship that can be switched off. One that is not listed is always on.
    struct ShipDome
    {
        // Which of the ship's models it is in, by its place in the list.
        i32 model;
    };
    static_assert(sizeof(ShipDome) == 4);
    static_assert(offsetof(ShipDome, model) == 0);

    // A material of one of a ship's models that glows by how hot it is, in quarters about the
    // ship's +Y.
    struct ShipGlow
    {
        // The material's name in that model's file. Not terminated; read during the call.
        char const* material;
        // In bytes.
        i32 material_length;
        // Which of the ship's models it is in, by its place in the list.
        i32 model;
        // A node of that model that asks for another model there, whose copy has the material
        // instead. As material.
        char const* marker;
        // In bytes. 0 for a material of the model's own.
        i32 marker_length;
        // cd/m^2 at a strength of 1, which is at 1834 K.
        f32 luminance;
    };
    static_assert(sizeof(ShipGlow) == 32);
    static_assert(offsetof(ShipGlow, material) == 0);
    static_assert(offsetof(ShipGlow, material_length) == 8);
    static_assert(offsetof(ShipGlow, model) == 12);
    static_assert(offsetof(ShipGlow, marker) == 16);
    static_assert(offsetof(ShipGlow, marker_length) == 24);
    static_assert(offsetof(ShipGlow, luminance) == 28);

    // A part of one of a ship's models that moves, along or about the joint its file gives it.
    struct ShipMove
    {
        // The node's name in that model's file. Not terminated; read during the call.
        char const* part;
        // In bytes.
        i32 part_length;
        // Which of the ship's models it is in, by its place in the list.
        i32 model;
        // Another part that moves, beside it in the file, that it goes along with. As part.
        char const* carrier;
        // In bytes. 0 for none.
        i32 carrier_length;
    };
    static_assert(sizeof(ShipMove) == 32);
    static_assert(offsetof(ShipMove, part) == 0);
    static_assert(offsetof(ShipMove, part_length) == 8);
    static_assert(offsetof(ShipMove, model) == 12);
    static_assert(offsetof(ShipMove, carrier) == 16);
    static_assert(offsetof(ShipMove, carrier_length) == 24);

    // Where an engine of a ship blows out gas that glows, and the light of that.
    struct ShipPlume
    {
        // The middle of the nozzle's end, in the ship's frame, metres.
        f64 x;
        // See x.
        f64 y;
        // See x.
        f64 z;
        // The direction it blows in. Any length but 0.
        f64 along_x;
        // See along_x.
        f64 along_y;
        // See along_x.
        f64 along_z;
        // The nozzle's, metres.
        f32 radius;
        // The plume's at a strength of 1, metres.
        f32 length;
        // cd/m^2 at a strength of 1.
        f32 luminance;
        // Candela at a strength of 1, on what is not indoors.
        f32 light;
    };
    static_assert(sizeof(ShipPlume) == 64);
    static_assert(offsetof(ShipPlume, x) == 0);
    static_assert(offsetof(ShipPlume, y) == 8);
    static_assert(offsetof(ShipPlume, z) == 16);
    static_assert(offsetof(ShipPlume, along_x) == 24);
    static_assert(offsetof(ShipPlume, along_y) == 32);
    static_assert(offsetof(ShipPlume, along_z) == 40);
    static_assert(offsetof(ShipPlume, radius) == 48);
    static_assert(offsetof(ShipPlume, length) == 52);
    static_assert(offsetof(ShipPlume, luminance) == 56);
    static_assert(offsetof(ShipPlume, light) == 60);

    // Where something looks from, in the ship's frame.
    struct Viewpoint
    {
        // Metres.
        f64 x;
        // See x.
        f64 y;
        // See x.
        f64 z;
        // The direction it looks in.
        f64 ahead_x;
        // See ahead_x.
        f64 ahead_y;
        // See ahead_x.
        f64 ahead_z;
        // The direction of the top of its picture, or near it.
        f64 up_x;
        // See up_x.
        f64 up_y;
        // See up_x.
        f64 up_z;
    };
    static_assert(sizeof(Viewpoint) == 72);
    static_assert(offsetof(Viewpoint, x) == 0);
    static_assert(offsetof(Viewpoint, y) == 8);
    static_assert(offsetof(Viewpoint, z) == 16);
    static_assert(offsetof(Viewpoint, ahead_x) == 24);
    static_assert(offsetof(Viewpoint, ahead_y) == 32);
    static_assert(offsetof(Viewpoint, ahead_z) == 40);
    static_assert(offsetof(Viewpoint, up_x) == 48);
    static_assert(offsetof(Viewpoint, up_y) == 56);
    static_assert(offsetof(Viewpoint, up_z) == 64);

    // A ship to put in the world.
    struct ShipSpawn
    {
        // Its own, from 1.
        u32 id;
        // The player it belongs to, or 0. The first ship of the player at this computer is the one
        // they are aboard.
        u32 owner;
        // Whether it is among the ships of a SimStep. One that is not is a body like any other,
        // which can come to rest.
        bool flown;
        // cd/m^2 of its models' emission at a strength of 1.
        f32 luminance;
        // The star or body it is placed from, as OrbitSpawn's, or -1 for the world's frame.
        i32 around;
        // Its origin: metres from the centre of that, in the world's axes, as are the two after.
        f64 x;
        // See x.
        f64 y;
        // See x.
        f64 z;
        // From its frame into the world's, a unit quaternion.
        f64 rotation_w;
        // See rotation_w.
        f64 rotation_x;
        // See rotation_w.
        f64 rotation_y;
        // See rotation_w.
        f64 rotation_z;
        // Of its centre of mass, m/s about the same, once its hull has loaded.
        f64 velocity_x;
        // See velocity_x.
        f64 velocity_y;
        // See velocity_x.
        f64 velocity_z;
        // rad/s in its own frame, likewise.
        f64 spin_x;
        // See spin_x.
        f64 spin_y;
        // See spin_x.
        f64 spin_z;
        // Kilograms.
        f64 mass;
        // What it is made from. The first is attached to nothing.
        ShipModel const* models;
        // How many, at least one.
        i32 model_count;
        // The pilot's, or null for a ship with no seat to fly from.
        Viewpoint const* pilot_eye;
        // What the view domes show, or null.
        Viewpoint const* sensor;
        // Its lamps, or null for none.
        ShipLight const* lights;
        // How many.
        i32 light_count;
        // How many displays.
        i32 display_count;
        // Its displays, or null for none.
        ShipDisplay const* displays;
        // Its domes that can be switched off, or null for none.
        ShipDome const* domes;
        // How many.
        i32 dome_count;
        // The model that is the pilot's seat, whose displays they can touch, or -1.
        i32 pilot_model;
        // Its materials that glow, or null for none.
        ShipGlow const* glows;
        // How many.
        i32 glow_count;
        // How many parts that move.
        i32 move_count;
        // Its parts that move, or null for none.
        ShipMove const* moves;
        // Its engines' plumes, or null for none.
        ShipPlume const* plumes;
        // How many.
        i32 plume_count;
    };
    static_assert(sizeof(ShipSpawn) == 248);
    static_assert(offsetof(ShipSpawn, id) == 0);
    static_assert(offsetof(ShipSpawn, owner) == 4);
    static_assert(offsetof(ShipSpawn, flown) == 8);
    static_assert(offsetof(ShipSpawn, luminance) == 12);
    static_assert(offsetof(ShipSpawn, around) == 16);
    static_assert(offsetof(ShipSpawn, x) == 24);
    static_assert(offsetof(ShipSpawn, y) == 32);
    static_assert(offsetof(ShipSpawn, z) == 40);
    static_assert(offsetof(ShipSpawn, rotation_w) == 48);
    static_assert(offsetof(ShipSpawn, rotation_x) == 56);
    static_assert(offsetof(ShipSpawn, rotation_y) == 64);
    static_assert(offsetof(ShipSpawn, rotation_z) == 72);
    static_assert(offsetof(ShipSpawn, velocity_x) == 80);
    static_assert(offsetof(ShipSpawn, velocity_y) == 88);
    static_assert(offsetof(ShipSpawn, velocity_z) == 96);
    static_assert(offsetof(ShipSpawn, spin_x) == 104);
    static_assert(offsetof(ShipSpawn, spin_y) == 112);
    static_assert(offsetof(ShipSpawn, spin_z) == 120);
    static_assert(offsetof(ShipSpawn, mass) == 128);
    static_assert(offsetof(ShipSpawn, models) == 136);
    static_assert(offsetof(ShipSpawn, model_count) == 144);
    static_assert(offsetof(ShipSpawn, pilot_eye) == 152);
    static_assert(offsetof(ShipSpawn, sensor) == 160);
    static_assert(offsetof(ShipSpawn, lights) == 168);
    static_assert(offsetof(ShipSpawn, light_count) == 176);
    static_assert(offsetof(ShipSpawn, display_count) == 180);
    static_assert(offsetof(ShipSpawn, displays) == 184);
    static_assert(offsetof(ShipSpawn, domes) == 192);
    static_assert(offsetof(ShipSpawn, dome_count) == 200);
    static_assert(offsetof(ShipSpawn, pilot_model) == 204);
    static_assert(offsetof(ShipSpawn, glows) == 208);
    static_assert(offsetof(ShipSpawn, glow_count) == 216);
    static_assert(offsetof(ShipSpawn, move_count) == 220);
    static_assert(offsetof(ShipSpawn, moves) == 224);
    static_assert(offsetof(ShipSpawn, plumes) == 232);
    static_assert(offsetof(ShipSpawn, plume_count) == 240);

    // A place on the ground of a scene that has one.
    struct GroundPose
    {
        // In: metres in the scene's frame, y over the ground there. Out: the same place in the
        // world's frame. As are the two after.
        f64 x;
        // See x.
        f64 y;
        // See x.
        f64 z;
        // Out: from the scene's frame into the world's, a unit quaternion.
        f64 rotation_w;
        // See rotation_w.
        f64 rotation_x;
        // See rotation_w.
        f64 rotation_y;
        // See rotation_w.
        f64 rotation_z;
    };
    static_assert(sizeof(GroundPose) == 56);
    static_assert(offsetof(GroundPose, x) == 0);
    static_assert(offsetof(GroundPose, y) == 8);
    static_assert(offsetof(GroundPose, z) == 16);
    static_assert(offsetof(GroundPose, rotation_w) == 24);
    static_assert(offsetof(GroundPose, rotation_x) == 32);
    static_assert(offsetof(GroundPose, rotation_y) == 40);
    static_assert(offsetof(GroundPose, rotation_z) == 48);

    // What a ship's instruments read.
    struct ShipData
    {
        // Metres above the radius of the body that pulls on the ship, or of the nearest if none
        // does.
        f64 altitude;
        // Metres a second.
        f64 speed;
        // Metres a second, away from that body.
        f64 vertical_speed;
        // -1 to 1, astern to ahead.
        f64 throttle;
        // What the engines give, in g.
        f64 engine_g;
        // Degrees a second, nose up.
        f64 pitch_rate;
        // Degrees a second, nose right.
        f64 yaw_rate;
        // Degrees a second, right side down.
        f64 roll_rate;
        // Metres from the centre of the body that pulls on the ship, in the world's axes, as are
        // the two after.
        f64 place_x;
        // See place_x.
        f64 place_y;
        // See place_x.
        f64 place_z;
        // Metres a second about that body, in the same axes, as are the two after.
        f64 velocity_x;
        // See velocity_x.
        f64 velocity_y;
        // See velocity_x.
        f64 velocity_z;
        // That body's, in metres.
        f64 body_radius;
        // The top of its atmosphere over the radius, in metres; 0 without one.
        f64 body_air;
        // Its gravitational parameter, m^3/s^2; 0 where nothing pulls, and then the eight before
        // mean nothing.
        f64 body_pull;
        // How long the bodies have gone round since this game began, seconds.
        f64 clock;
        // Which that body is, as OrbitSpawn's around, or -1.
        i32 body;
        // The main drive may go to its boosted thrust.
        bool boost;
        // Flight assist is on.
        bool assist;
    };
    static_assert(sizeof(ShipData) == 152);
    static_assert(offsetof(ShipData, altitude) == 0);
    static_assert(offsetof(ShipData, speed) == 8);
    static_assert(offsetof(ShipData, vertical_speed) == 16);
    static_assert(offsetof(ShipData, throttle) == 24);
    static_assert(offsetof(ShipData, engine_g) == 32);
    static_assert(offsetof(ShipData, pitch_rate) == 40);
    static_assert(offsetof(ShipData, yaw_rate) == 48);
    static_assert(offsetof(ShipData, roll_rate) == 56);
    static_assert(offsetof(ShipData, place_x) == 64);
    static_assert(offsetof(ShipData, place_y) == 72);
    static_assert(offsetof(ShipData, place_z) == 80);
    static_assert(offsetof(ShipData, velocity_x) == 88);
    static_assert(offsetof(ShipData, velocity_y) == 96);
    static_assert(offsetof(ShipData, velocity_z) == 104);
    static_assert(offsetof(ShipData, body_radius) == 112);
    static_assert(offsetof(ShipData, body_air) == 120);
    static_assert(offsetof(ShipData, body_pull) == 128);
    static_assert(offsetof(ShipData, clock) == 136);
    static_assert(offsetof(ShipData, body) == 144);
    static_assert(offsetof(ShipData, boost) == 148);
    static_assert(offsetof(ShipData, assist) == 149);

    // A flown ship for one step of the simulation: how it is, and, filled in by .NET, what its
    // engines do.
    struct ShipStep
    {
        // Its id, from 1.
        u32 ship;
        // As throttle.
        bool boost;
        // As throttle.
        bool assist;
        // The star or body it is placed from, as ShipSpawn's: the one that pulls on it.
        i32 around;
        // Its origin: metres from the centre of that, in the world's axes, as are the two after.
        f64 position_x;
        // See position_x.
        f64 position_y;
        // See position_x.
        f64 position_z;
        // Of its centre of mass, m/s about the same.
        f64 velocity_x;
        // See velocity_x.
        f64 velocity_y;
        // See velocity_x.
        f64 velocity_z;
        // From the ship's frame to the world's.
        f64 rotation_w;
        // See rotation_w.
        f64 rotation_x;
        // See rotation_w.
        f64 rotation_y;
        // See rotation_w.
        f64 rotation_z;
        // rad/s in the ship's frame. In, as the step begins; out, as it is to end.
        f64 spin_x;
        // See spin_x.
        f64 spin_y;
        // See spin_x.
        f64 spin_z;
        // Out: from its engines, m/s^2 in the ship's frame.
        f64 acceleration_x;
        // See acceleration_x.
        f64 acceleration_y;
        // See acceleration_x.
        f64 acceleration_z;
        // In and out: how its lever stands, for its instruments, as in ShipData.
        f64 throttle;
    };
    static_assert(sizeof(ShipStep) == 152);
    static_assert(offsetof(ShipStep, ship) == 0);
    static_assert(offsetof(ShipStep, boost) == 4);
    static_assert(offsetof(ShipStep, assist) == 5);
    static_assert(offsetof(ShipStep, around) == 8);
    static_assert(offsetof(ShipStep, position_x) == 16);
    static_assert(offsetof(ShipStep, position_y) == 24);
    static_assert(offsetof(ShipStep, position_z) == 32);
    static_assert(offsetof(ShipStep, velocity_x) == 40);
    static_assert(offsetof(ShipStep, velocity_y) == 48);
    static_assert(offsetof(ShipStep, velocity_z) == 56);
    static_assert(offsetof(ShipStep, rotation_w) == 64);
    static_assert(offsetof(ShipStep, rotation_x) == 72);
    static_assert(offsetof(ShipStep, rotation_y) == 80);
    static_assert(offsetof(ShipStep, rotation_z) == 88);
    static_assert(offsetof(ShipStep, spin_x) == 96);
    static_assert(offsetof(ShipStep, spin_y) == 104);
    static_assert(offsetof(ShipStep, spin_z) == 112);
    static_assert(offsetof(ShipStep, acceleration_x) == 120);
    static_assert(offsetof(ShipStep, acceleration_y) == 128);
    static_assert(offsetof(ShipStep, acceleration_z) == 136);
    static_assert(offsetof(ShipStep, throttle) == 144);

    // One step of the simulation.
    struct SimStep
    {
        // Steps before it, since the physics began.
        u64 number;
        // How long it is.
        f64 seconds;
        // How long the bodies have gone round before it, since this game began, seconds.
        f64 clock;
        // Every flown ship with a body, in the order they step in.
        ShipStep* ships;
        // How many.
        i32 ship_count;
    };
    static_assert(sizeof(SimStep) == 40);
    static_assert(offsetof(SimStep, number) == 0);
    static_assert(offsetof(SimStep, seconds) == 8);
    static_assert(offsetof(SimStep, clock) == 16);
    static_assert(offsetof(SimStep, ships) == 24);
    static_assert(offsetof(SimStep, ship_count) == 32);

    // One file of a universe that was saved. Its texts are UTF-8, not terminated, and .NET's until
    // the next save_list.
    struct SaveInfo
    {
        // The universe's folder, which every other call names it by.
        char const* folder;
        // In bytes.
        i32 folder_length;
        // 0 for the universe as it was left, and 1 and up for the saves before that.
        i32 older;
        // What the player called it.
        char const* name;
        // In bytes.
        i32 name_length;
        // The date and time it was saved, here, for people.
        char const* when;
        // In bytes.
        i32 when_length;
        // Why it cannot be loaded, for people. Empty if it can.
        char const* problem;
        // In bytes.
        i32 problem_length;
        // What to know before loading it, likewise: mods in another version. Empty for nothing.
        char const* note;
        // In bytes.
        i32 note_length;
    };
    static_assert(sizeof(SaveInfo) == 80);
    static_assert(offsetof(SaveInfo, folder) == 0);
    static_assert(offsetof(SaveInfo, folder_length) == 8);
    static_assert(offsetof(SaveInfo, older) == 12);
    static_assert(offsetof(SaveInfo, name) == 16);
    static_assert(offsetof(SaveInfo, name_length) == 24);
    static_assert(offsetof(SaveInfo, when) == 32);
    static_assert(offsetof(SaveInfo, when_length) == 40);
    static_assert(offsetof(SaveInfo, problem) == 48);
    static_assert(offsetof(SaveInfo, problem_length) == 56);
    static_assert(offsetof(SaveInfo, note) == 64);
    static_assert(offsetof(SaveInfo, note_length) == 72);

    // Every universe there is, filled in by .NET.
    struct SaveList
    {
        // The last saved first, and each followed by its older ones. .NET's until the next
        // save_list.
        SaveInfo const* saves;
        // How many.
        i32 count;
    };
    static_assert(sizeof(SaveList) == 16);
    static_assert(offsetof(SaveList, saves) == 0);
    static_assert(offsetof(SaveList, count) == 8);

    // An action of the bindings.
    struct ActionName
    {
        // Such as thrust. Not terminated; read during the call.
        char const* name;
        // In bytes.
        i32 name_length;
    };
    static_assert(sizeof(ActionName) == 16);
    static_assert(offsetof(ActionName, name) == 0);
    static_assert(offsetof(ActionName, name_length) == 8);

    // An action this frame, as input::ActionState.
    struct ActionValue
    {
        // Its value, or the first part of it.
        f32 x;
        // The second part, or 0.
        f32 y;
        // The third part, or 0.
        f32 z;
        // How often it was pressed since the last frame.
        u32 fired;
        // Held, or not 0.
        bool active;
    };
    static_assert(sizeof(ActionValue) == 20);
    static_assert(offsetof(ActionValue, x) == 0);
    static_assert(offsetof(ActionValue, y) == 4);
    static_assert(offsetof(ActionValue, z) == 8);
    static_assert(offsetof(ActionValue, fired) == 12);
    static_assert(offsetof(ActionValue, active) == 16);

    // What the player does this frame.
    struct ClientInput
    {
        // One for each ActionName, in their order.
        ActionValue const* actions;
        // How many.
        i32 action_count;
        // The player at this computer, from 1.
        u32 player;
        // The flown ship they are aboard, or 0.
        u32 ship;
        // Whether they are in its pilot's seat.
        bool in_seat;
        // The display they point at, by its place among client_start's, or -1.
        i32 pointed;
        // Where on it, in its units.
        f32 pointed_x;
        // See pointed_x.
        f32 pointed_y;
        // How often they pressed there since the last frame.
        u32 presses;
        // How far they scrolled there since the last frame, in notches of a wheel, + up.
        f32 scroll;
    };
    static_assert(sizeof(ClientInput) == 48);
    static_assert(offsetof(ClientInput, actions) == 0);
    static_assert(offsetof(ClientInput, action_count) == 8);
    static_assert(offsetof(ClientInput, player) == 12);
    static_assert(offsetof(ClientInput, ship) == 16);
    static_assert(offsetof(ClientInput, in_seat) == 20);
    static_assert(offsetof(ClientInput, pointed) == 24);
    static_assert(offsetof(ClientInput, pointed_x) == 28);
    static_assert(offsetof(ClientInput, pointed_y) == 32);
    static_assert(offsetof(ClientInput, presses) == 36);
    static_assert(offsetof(ClientInput, scroll) == 40);

    // One shape or line of text on a display. Lengths and positions are in the display's units, x
    // to the right and y down from its top left.
    struct DrawCommand
    {
        // Which says what the rest mean.
        DrawKind kind;
        // sRGB, red in the lowest byte, then green, blue and alpha.
        u32 colour;
        // See DrawKind.
        f32 x0;
        // See DrawKind.
        f32 y0;
        // See DrawKind.
        f32 x1;
        // See DrawKind.
        f32 y1;
        // A line's width, or a text's height.
        f32 size;
        // An arc's start, or the way a rectangle's gradient runs, degrees clockwise from up.
        f32 from;
        // An arc's end, likewise.
        f32 to;
        // Of text.
        TextAlign align;
        // Where its text starts in the display's text, in bytes.
        i32 text_start;
        // In bytes.
        i32 text_length;
        // Where a rectangle's gradient ends, colour being where it starts. The same as colour for a
        // plain one.
        u32 colour_to;
        // Of the corners of a rectangle, an outline or an image.
        f32 radius;
        // Which picture, as add_image numbered it.
        i32 image;
        // What text is written in, as add_font numbered it, or 0 for the displays' own.
        i32 font;
    };
    static_assert(sizeof(DrawCommand) == 64);
    static_assert(offsetof(DrawCommand, kind) == 0);
    static_assert(offsetof(DrawCommand, colour) == 4);
    static_assert(offsetof(DrawCommand, x0) == 8);
    static_assert(offsetof(DrawCommand, y0) == 12);
    static_assert(offsetof(DrawCommand, x1) == 16);
    static_assert(offsetof(DrawCommand, y1) == 20);
    static_assert(offsetof(DrawCommand, size) == 24);
    static_assert(offsetof(DrawCommand, from) == 28);
    static_assert(offsetof(DrawCommand, to) == 32);
    static_assert(offsetof(DrawCommand, align) == 36);
    static_assert(offsetof(DrawCommand, text_start) == 40);
    static_assert(offsetof(DrawCommand, text_length) == 44);
    static_assert(offsetof(DrawCommand, colour_to) == 48);
    static_assert(offsetof(DrawCommand, radius) == 52);
    static_assert(offsetof(DrawCommand, image) == 56);
    static_assert(offsetof(DrawCommand, font) == 60);

    // What to draw on a display for one frame, filled in by .NET.
    struct DisplayFrame
    {
        // In the order to draw them. .NET's, and valid until its next frame.
        DrawCommand const* commands;
        // Every text of the display, one after another. As commands.
        char const* text;
        // How many commands.
        i32 command_count;
        // In bytes.
        i32 text_length;
        // The colour behind it all, as DrawCommand's.
        u32 back;
        // Whether it has power. One without is dark glass.
        bool lit;
    };
    static_assert(sizeof(DisplayFrame) == 32);
    static_assert(offsetof(DisplayFrame, commands) == 0);
    static_assert(offsetof(DisplayFrame, text) == 8);
    static_assert(offsetof(DisplayFrame, command_count) == 16);
    static_assert(offsetof(DisplayFrame, text_length) == 20);
    static_assert(offsetof(DisplayFrame, back) == 24);
    static_assert(offsetof(DisplayFrame, lit) == 28);

    // One frame of the mods' client half.
    struct ClientFrame
    {
        // The ship as it is now, for what moves.
        ShipData const* live;
        // The same a moment ago, for numbers to read.
        ShipData const* held;
        // One for each DisplayInfo, in their order.
        DisplayFrame* displays;
        // How many displays.
        i32 display_count;
        // How many domes.
        i32 dome_count;
        // One for each ShipDome of the ship, in their order: 1 if it has power and 0 if not, filled
        // in by .NET.
        u8* domes_lit;
        // Four for each ShipGlow of the ship, in their order: kelvin, of the quarters about its +Y
        // at +X -Z, -X -Z, -X +Z and +X +Z, filled in by .NET.
        f32* glows;
        // How many ShipGlows.
        i32 glow_count;
        // How many ShipMoves.
        i32 move_count;
        // One for each ShipMove of the ship, in their order: metres or degrees from how it was
        // modelled, filled in by .NET.
        f32* moves;
        // Three for each ShipPlume of the ship, in their order: its strength, 0 for none; how much
        // of its colour is neon's, 0 to 1; and its pulses a second, 0 for a steady one. Filled in
        // by .NET.
        f32* plumes;
        // How many ShipPlumes.
        i32 plume_count;
    };
    static_assert(sizeof(ClientFrame) == 80);
    static_assert(offsetof(ClientFrame, live) == 0);
    static_assert(offsetof(ClientFrame, held) == 8);
    static_assert(offsetof(ClientFrame, displays) == 16);
    static_assert(offsetof(ClientFrame, display_count) == 24);
    static_assert(offsetof(ClientFrame, dome_count) == 28);
    static_assert(offsetof(ClientFrame, domes_lit) == 32);
    static_assert(offsetof(ClientFrame, glows) == 40);
    static_assert(offsetof(ClientFrame, glow_count) == 48);
    static_assert(offsetof(ClientFrame, move_count) == 52);
    static_assert(offsetof(ClientFrame, moves) == 56);
    static_assert(offsetof(ClientFrame, plumes) == 64);
    static_assert(offsetof(ClientFrame, plume_count) == 72);

    // What .NET may call in the engine. Main thread only unless a function says otherwise.
    struct EngineApi
    {
        // One line in the engine's log. Any thread.
        void (*log)(LogLevel level, char const* text, i32 length) noexcept;
        // All that .NET knows of an exception that is about to stop the game, for the crash report.
        // It is in the log already.
        void (*fault)(char const* text, i32 length) noexcept;
        // Puts a star in the world. This and the three after it only during sim_start.
        void (*add_star)(StarSpawn const* star) noexcept;
        // Puts a planet or a moon in the world.
        void (*add_body)(BodySpawn const* body) noexcept;
        // Puts a ship in the world. Its models load while the game runs.
        void (*add_ship)(ShipSpawn const* ship) noexcept;
        // Where a place in the scene is in the world. False in a scene without ground, and then
        // nothing is written.
        bool (*on_ground)(GroundPose* pose) noexcept;
        // Has a picture loaded for pages to draw, a PNG or JPG that is there. Only during
        // client_start. Returns its number for DrawCommand, from 0 in each game.
        i32 (*add_image)(char const* file, i32 length) noexcept;
        // Opens a TrueType or OpenType font for pages to write in. Returns its number, from 1 and
        // the same for the same file, or -1 if it does not open, which is logged.
        i32 (*add_font)(char const* file, i32 length) noexcept;
        // How far a character moves the pen, over the height of the line, before it is rounded to
        // whole texels. 0 for a font that is not there.
        f32 (*font_step)(i32 font, u32 character) noexcept;
    };
    static_assert(sizeof(EngineApi) == 72);
    static_assert(offsetof(EngineApi, log) == 0);
    static_assert(offsetof(EngineApi, fault) == 8);
    static_assert(offsetof(EngineApi, add_star) == 16);
    static_assert(offsetof(EngineApi, add_body) == 24);
    static_assert(offsetof(EngineApi, add_ship) == 32);
    static_assert(offsetof(EngineApi, on_ground) == 40);
    static_assert(offsetof(EngineApi, add_image) == 48);
    static_assert(offsetof(EngineApi, add_font) == 56);
    static_assert(offsetof(EngineApi, font_step) == 64);

    // What the engine may call in .NET, from the main thread.
    struct ManagedApi
    {
        // Begins a game: new simulation halves of the mods, in place of any there were, which put
        // the ships and all else in the world. After a save_read it goes on from that save, once,
        // in the scene that says. client_start follows, on all but a server. Returns 0, or -1 if a
        // mod threw, having called fault.
        i32 (*sim_start)(char const* scene, i32 length) noexcept;
        // One step of the simulation, before the physics' own. Returns 0, or -1 if a mod threw,
        // having called fault: the game stops then, and the ships are as they were.
        i32 (*sim_step)(SimStep const* step) noexcept;
        // Says which folder the universes are in, for the calls below. It need not be there yet.
        void (*saves_at)(char const* directory, i32 length) noexcept;
        // Reads every universe there is. False if the folder cannot be read, which is logged.
        bool (*save_list)(SaveList* list) noexcept;
        // Finds a folder for a new universe of a name, which no other has, and makes nothing.
        // Writes it to folder and returns its length in bytes, or 0 if the name has nothing to go
        // by or folder is too short.
        i32 (*save_new)(char const* name, i32 name_length, char* folder, i32 capacity) noexcept;
        // Saves the game, between two steps. The step has every ship, flown or not, as it is now,
        // and as its number the steps so far. Returns 0, -1 if the file could not be written, which
        // is logged and leaves the one before, or -2 if a mod threw, having called fault.
        i32 (*save_write)(SimStep const* now, char const* folder, i32 folder_length, char const* name, i32 name_length) noexcept;
        // Reads and checks a save, for the next sim_start to go on from. The game that runs is left
        // alone. False if it cannot be loaded, which is logged. An empty folder forgets the one
        // read.
        bool (*save_read)(char const* folder, i32 folder_length, i32 older) noexcept;
        // Deletes a universe, older saves and all. False if it could not, which is logged.
        bool (*save_delete)(char const* folder, i32 folder_length) noexcept;
        // Every action there is. Before client_start, and again whenever the bindings change.
        void (*client_actions)(ActionName const* names, i32 count) noexcept;
        // The player's input, each frame before its steps. Returns 0, or -1 if a mod threw, having
        // called fault.
        i32 (*client_input)(ClientInput const* input) noexcept;
        // Starts new client halves of the mods, once the engine can draw and after sim_start. The
        // displays are those of the ship the player is aboard, 0 for none. Never on a server.
        // Returns 0, or -1 if a mod threw, having called fault.
        i32 (*client_start)(u32 ship, DisplayInfo const* displays, i32 count) noexcept;
        // Asks for a page on one of the displays client_start named, both by name, from the next
        // step on. For scenarios. False if there is no such display or page.
        bool (*client_show_page)(char const* display, i32 display_length, char const* page, i32 page_length) noexcept;
        // Asks for a knob of client_start's ship to be turned to one of its positions, both by
        // name, before the next step. For scenarios. False if there is no such knob or position.
        bool (*client_turn_knob)(char const* knob, i32 knob_length, char const* position, i32 position_length) noexcept;
        // Draws every display's page. Returns 0, or -1 if one threw, having called fault: the game
        // stops then.
        i32 (*client_frame)(ClientFrame const* frame) noexcept;
        // Tells every mod the game is ending, dependents first. The engine is still up. Returns 0,
        // or -1 if a mod threw, which is logged.
        i32 (*shutdown)() noexcept;
        // Ends the process through .NET's own shutdown. Does not return.
        void (*exit)(i32 code) noexcept;
    };
    static_assert(sizeof(ManagedApi) == 128);
    static_assert(offsetof(ManagedApi, sim_start) == 0);
    static_assert(offsetof(ManagedApi, sim_step) == 8);
    static_assert(offsetof(ManagedApi, saves_at) == 16);
    static_assert(offsetof(ManagedApi, save_list) == 24);
    static_assert(offsetof(ManagedApi, save_new) == 32);
    static_assert(offsetof(ManagedApi, save_write) == 40);
    static_assert(offsetof(ManagedApi, save_read) == 48);
    static_assert(offsetof(ManagedApi, save_delete) == 56);
    static_assert(offsetof(ManagedApi, client_actions) == 64);
    static_assert(offsetof(ManagedApi, client_input) == 72);
    static_assert(offsetof(ManagedApi, client_start) == 80);
    static_assert(offsetof(ManagedApi, client_show_page) == 88);
    static_assert(offsetof(ManagedApi, client_turn_knob) == 96);
    static_assert(offsetof(ManagedApi, client_frame) == 104);
    static_assert(offsetof(ManagedApi, shutdown) == 112);
    static_assert(offsetof(ManagedApi, exit) == 120);
}
