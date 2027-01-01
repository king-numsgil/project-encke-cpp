#pragma once

#include "assets/handle.hpp"
#include "assets/screen_quad.hpp"

namespace encke
{
    // Holes in a material where its albedo map's alpha is under `cutoff`:
    // gratings, meshes, perforated plate. Only what is drawn has them, and its
    // shadow; a collider is its triangles whole. Alone among materials, one of
    // these may be drawn from both sides.
    struct Cutout
    {
        f32  cutoff       = 0.5f;
        bool double_sided = false;
    };

    // A part's triangles kept on the CPU after its mesh has gone to the GPU,
    // in the mesh's own space, for a collider built from it.
    struct CollisionMesh
    {
        vector<f32vec3> positions;
        vector<u32>     indices;
    };

    // A node that is a physics shape rather than something drawn: it has a
    // `physics` in its glTF extras, "convex_hull" of its mesh's vertices or
    // "box" of `half_extents` about its origin. Never rendered.
    struct NodeShape
    {
        enum class Kind : u8
        {
            None,
            ConvexHull,
            Box,
        };

        Kind    kind = Kind::None;
        f64vec3 half_extents{0.0};   // for a box, in the node's frame
    };

    // A node whose mesh is a view dome: its glTF extras say `"screen":
    // "seat_dome"`, with `fov_deg` and `el_deg`. The mesh is a patch of a sphere
    // about the viewer's eye, its UVs angular (SCREENS.md beside the model):
    // u runs from `azimuth` on the viewer's left to -`azimuth` on the right,
    // v from `elevation_high` at the top to `elevation_low`. Radians, in the
    // node's frame, +Z ahead, +Y up, +X the viewer's left.
    struct DomeScreen
    {
        f64 azimuth        = 0.0;
        f64 elevation_low  = 0.0;
        f64 elevation_high = 0.0;
    };

    // How a part moves, from its node's glTF extras: a `joint` that is a
    // "hinge" or a "slide", and an `axis` such as "-Y", in the node's own space.
    struct NodeJoint
    {
        bool    slides = false;       // along the axis, metres; else about it, by the right hand
        f64vec3 axis{0.0, 1.0, 0.0};
    };

    // A loaded model: its node tree, and each node's mesh as parts that are
    // one mesh asset and one material asset each. The AssetManager makes it
    // from a glTF; Scene::spawn instances it.
    struct ModelPart
    {
        MeshHandle     mesh;
        MaterialHandle material;

        // glTF factors, copied onto each Renderable made from the part.
        f32vec3 albedo{1.0f};
        f32     roughness = 1.0f;
        f32     metallic  = 1.0f;
        f32vec3 emissive{0.0f};   // relative; the scene scales it to luminance

        string material_name;     // in the file, for what the game does to one by name

        std::shared_ptr<CollisionMesh const> collision;

        // For a mesh that is one, as every display's is.
        optional<ScreenQuad> quad;
    };

    // One glTF mesh: a part per primitive, each drawn by its own entity.
    struct ModelMesh
    {
        vector<ModelPart> parts;
    };

    // The file's node hierarchy, parents before children, already in
    // Transform's terms: scale is the node's own and not inherited, so a
    // position is an unscaled offset in the parent's rotated frame. glTF's
    // inherited scale is folded in by load_gltf.
    struct ModelNode
    {
        string        name;
        optional<u32> parent;   // into Model::nodes
        f64vec3       position{0.0};
        f64quat       rotation{1.0, 0.0, 0.0, 0.0};
        f64vec3       scale{1.0};
        optional<u32> mesh;     // into Model::meshes

        // A door, hatch or other part that turns or slides: the node has a
        // `joint` in its glTF extras. It is modelled in one pose, so a static
        // collider would hold it there.
        bool moving = false;

        // Its joint, if its extras say enough of it to move it by.
        optional<NodeJoint> joint;

        NodeShape shape;

        optional<DomeScreen> dome;

        // The `screen` its glTF extras name, such as "seat_centre"; empty for
        // a node that is none.
        string screen;

        // A marker: another model goes here, the file beside this one that the
        // `asset` in its glTF extras names. None for most nodes.
        ModelHandle asset;
    };

    struct Model
    {
        vector<ModelMesh> meshes;
        vector<ModelNode> nodes;
        f64vec3           min{0.0};   // model space, over every instanced part
        f64vec3           max{0.0};
    };
}
