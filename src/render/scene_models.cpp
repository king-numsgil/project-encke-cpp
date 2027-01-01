#include "core/pch.hpp"

#include "render/scene.hpp"

#include "assets/asset_manager.hpp"
#include "core/log.hpp"
#include "physics/components.hpp"
#include "render/instrument_atlas.hpp"

#include <algorithm>
#include <cmath>

// A loaded model's nodes as entities.
namespace encke
{
    namespace
    {
        // A place in line under `parent`'s, the same on every run, and no other
        // child's or part's but by a rare chance (SplitMix64's mixing).
        u64 order_under(u64 parent, u64 child)
        {
            u64 mixed = parent * 0x9e3779b97f4a7c15u + child + 1u;
            mixed     = (mixed ^ (mixed >> 30u)) * 0xbf58476d1ce4e5b9u;
            mixed     = (mixed ^ (mixed >> 27u)) * 0x94d049bb133111ebu;
            return mixed ^ (mixed >> 31u);
        }

        // Models on a node count from here, clear of the parts.
        constexpr u64 kFirstModelChild = u64{1} << 32u;

        // Whether a screen measures `expected` metres, within 2%.
        bool measures(ScreenQuad const& quad, f32vec3 const& scale, f32vec2 expected)
        {
            auto const near = [](f32 value, f32 wanted) { return std::abs(value - wanted) <= 0.02f * wanted; };
            return near(glm::length(quad.across * scale), expected.x) && near(glm::length(quad.down * scale), expected.y);
        }
    }

    void Scene::instantiate(entt::entity root, Model const& model, ModelSpawn const& spawn)
    {
        f64vec3 const extent = model.max - model.min;
        f64 const     widest = std::max({extent.x, extent.y, extent.z});
        f64 const     scale  = spawn.fit.has_value() && widest > 0.0 ? *spawn.fit / widest
                                                                     : spawn.scale;

        // In the root's frame, so it is along the root's +Y whatever the
        // root's orientation.
        f64vec3 const lift = spawn.rest_on_root ? f64vec3{0.0, -model.min.y * scale, 0.0}
                                                : f64vec3{0.0};

        using Collision = ModelSpawn::Collision;

        // Parents precede children, so each node's parent entity exists by
        // the time it is reached, and whether its parent collides.
        vector<entt::entity> nodes(model.nodes.size(), entt::entity{entt::null});
        vector<u8>           solid(model.nodes.size(), 0);
        u64                  colliders = 0;
        u64                  pieces    = 0;

        // Where each node is in the root's frame, and which glows were found.
        vector<f64vec3> placed(model.nodes.size(), f64vec3{0.0});
        vector<f64quat> turned(model.nodes.size(), f64quat{1.0, 0.0, 0.0, 0.0});
        vector<u8>      glowing(spawn.glows.size(), 0);
        for (size_t index = 0; index < model.nodes.size(); ++index)
        {
            ModelNode const& node = model.nodes[index];

            bool const excluded = (spawn.collision == Collision::Mesh && node.moving) ||
                                  std::ranges::any_of(spawn.no_collision, [&](string const& prefix) {
                                      return node.name.starts_with(prefix);
                                  });
            solid[index] = spawn.collision != Collision::None && !excluded &&
                           (!node.parent.has_value() || solid[*node.parent] != 0);

            // Uniform, so it commutes with every rotation above: scaling each
            // offset and size is exactly scaling the whole model.
            f32vec3 const size{node.scale * scale};

            bool const top = !node.parent.has_value();
            placed[index]  = top ? node.position * scale + lift
                                 : placed[*node.parent] + turned[*node.parent] * (node.position * scale);
            turned[index]  = top ? node.rotation : turned[*node.parent] * node.rotation;

            entt::entity const entity = registry.create();
            registry.emplace<Transform>(entity, Transform{
                                                    .position = node.position * scale +
                                                                (top ? lift : f64vec3{0.0}),
                                                    .rotation = node.rotation,
                                                    .scale    = size,
                                                    .parent   = top ? root : nodes[*node.parent],
                                                });
            nodes[index] = entity;

            // A physics shape is never drawn. A box is the node's own; a hull
            // is each part's, on an entity of its own like a drawn part.
            if (node.shape.kind != NodeShape::Kind::None)
            {
                if (spawn.shapes_ship == entt::null)
                {
                    continue;
                }
                physics::ShipShape piece{
                    .role  = node.name.starts_with("VOL_") ? physics::ShipShape::Role::Volume
                                                           : physics::ShipShape::Role::Hull,
                    .ship  = spawn.shapes_ship,
                    .shape = node.shape,
                    .mesh  = nullptr,
                    .order = 0,
                };
                if (node.shape.kind == NodeShape::Kind::Box)
                {
                    piece.order = order_under(spawn.order, pieces++);
                    registry.emplace<physics::ShipShape>(entity, piece);
                }
                else if (node.mesh.has_value())
                {
                    for (ModelPart const& part : model.meshes[*node.mesh].parts)
                    {
                        entt::entity const hull = registry.create();
                        registry.emplace<Transform>(hull, Transform{.scale = size, .parent = entity});
                        piece.mesh  = part.collision;
                        piece.order = order_under(spawn.order, pieces++);
                        registry.emplace<physics::ShipShape>(hull, piece);
                    }
                }
                continue;
            }

            if (!node.mesh.has_value())
            {
                continue;
            }

            if (spawn.pilots && node.dome.has_value())
            {
                eye_mount_  = entity;
                mount_rest_ = Transform{};
            }

            auto const display = std::ranges::find(spawn.displays, node.screen, &ModelSpawn::Display::screen);

            // One entity per part, as an entity draws one mesh. Scale is not
            // inherited, so each repeats the node's.
            for (ModelPart const& part : model.meshes[*node.mesh].parts)
            {
                entt::entity const drawn = registry.create();
                registry.emplace<Transform>(drawn, Transform{.scale = size, .parent = entity});
                registry.emplace<Renderable>(drawn, Renderable{
                                                        .mesh      = part.mesh,
                                                        .material  = part.material,
                                                        .albedo    = part.albedo,
                                                        .roughness = part.roughness,
                                                        .emissive  = part.emissive * spawn.luminance,
                                                        .metallic  = part.metallic,
                                                    });
                if (spawn.indoors)
                {
                    registry.emplace<Indoors>(drawn);
                }
                if (node.dome.has_value())
                {
                    registry.emplace<ViewScreen>(drawn, ViewScreen{
                                                            .azimuth        = node.dome->azimuth,
                                                            .elevation_low  = node.dome->elevation_low,
                                                            .elevation_high = node.dome->elevation_high,
                                                        });
                    if (spawn.dome.has_value())
                    {
                        registry.emplace<DomePower>(drawn, DomePower{.index = *spawn.dome, .lit = true});
                    }
                }
                auto const hot = std::ranges::find_if(spawn.glows, [&](ModelSpawn::HotMaterial const& glow) {
                    return glow.marker.empty() && glow.material == part.material_name;
                });
                if (hot != spawn.glows.end())
                {
                    f64mat3 const turn{turned[index]};
                    auto const    row = [&](glm::length_t axis) {
                        return f32vec4{static_cast<f32>(turn[0][axis]) * size.x, static_cast<f32>(turn[1][axis]) * size.y,
                                       static_cast<f32>(turn[2][axis]) * size.z, static_cast<f32>(placed[index][axis])};
                    };
                    registry.emplace<Glow>(drawn, Glow{.index     = hot->index,
                                                       .luminance = hot->luminance,
                                                       .across_x  = row(0),
                                                       .across_z  = row(2),
                                                       .kelvin    = f32vec4{0.0f}});
                    glowing[static_cast<size_t>(hot - spawn.glows.begin())] = 1;
                }
                if (display != spawn.displays.end())
                {
                    registry.emplace<InstrumentScreen>(
                        drawn, InstrumentScreen{.region = instruments::uv_region(display->region),
                                                .index  = display->index,
                                                .lit    = true,
                                                .touch  = display->touchable ? part.quad : nullopt});
                    if (display->touchable && !part.quad.has_value())
                    {
                        log::warn("scene: the display %s is not a flat rectangle of four vertices; it cannot be touched",
                                  display->name.c_str());
                    }
                    if (part.quad.has_value() && !measures(*part.quad, size, display->size))
                    {
                        log::warn("scene: the display %s is not %g by %g m in its model; its pages are stretched",
                                  display->name.c_str(), static_cast<f64>(display->size.x),
                                  static_cast<f64>(display->size.y));
                    }
                }
                if (solid[index] != 0 && part.collision != nullptr)
                {
                    registry.emplace<physics::StaticCollider>(
                        drawn, physics::StaticCollider{
                                   .shape = spawn.collision == Collision::Mesh ? physics::StaticCollider::Shape::Mesh
                                                                               : physics::StaticCollider::Shape::Hull,
                                   .mesh  = part.collision,
                                   .space = spawn.collision_space,
                                   .world = spawn.collide_in_world,
                                   .order = order_under(spawn.order, colliders++),
                               });
                }
            }
        }

        // Once every node has its entity, for those that carry others.
        auto const find_node = [&](string const& name) -> optional<size_t> {
            auto const found = std::ranges::find(model.nodes, name, &ModelNode::name);
            return found != model.nodes.end() ? optional{static_cast<size_t>(found - model.nodes.begin())} : nullopt;
        };
        for (ModelSpawn::Move const& move : spawn.moves)
        {
            optional<size_t> const part = find_node(move.part);
            if (!part.has_value() || !model.nodes[*part].joint.has_value())
            {
                note_mistake("the ship is to move the part \"" + move.part + "\", " +
                             (part.has_value() ? "which has no joint in its model" : "which its model does not have"));
                continue;
            }
            ModelNode const&       node    = model.nodes[*part];
            optional<size_t> const carrier = move.carrier.empty() ? nullopt : find_node(move.carrier);
            if (!move.carrier.empty() &&
                (!carrier.has_value() || carrier == part || model.nodes[*carrier].parent != node.parent ||
                 !std::ranges::contains(spawn.moves, move.carrier, &ModelSpawn::Move::part)))
            {
                note_mistake("the ship's part \"" + move.part + "\" is to go along with \"" + move.carrier +
                             "\", which is not a part that moves beside it");
                continue;
            }
            Transform const& rest = registry.get<Transform>(nodes[*part]);
            registry.emplace_or_replace<MovingPart>(
                nodes[*part], MovingPart{.index    = move.index,
                                         .slides   = node.joint->slides,
                                         .axis     = node.joint->axis,
                                         .scale    = scale,
                                         .position = rest.position,
                                         .rotation = rest.rotation,
                                         .carrier  = carrier.has_value() ? nodes[*carrier] : entt::entity{entt::null}});
        }

        for (ModelSpawn::Display const& display : spawn.displays)
        {
            if (!std::ranges::contains(model.nodes, display.screen, &ModelNode::screen))
            {
                note_mistake("the ship's display " + display.name + " is the screen \"" + display.screen +
                             "\", which its model does not have");
            }
        }

        // Spawned by the next update, under the node, which may be before
        // their model is Ready.
        for (ModelSpawn::Attachment const& attachment : spawn.attachments)
        {
            auto const found = std::ranges::find(model.nodes, attachment.node, &ModelNode::name);
            if (found == model.nodes.end())
            {
                log::warn("scene: no node %s to attach a model to", attachment.node.c_str());
                continue;
            }
            size_t const       at    = static_cast<size_t>(found - model.nodes.begin());
            entt::entity const child = registry.create();
            registry.emplace<Transform>(child, Transform{.parent = nodes[at]});
            registry.emplace<ModelSpawn>(child, ModelSpawn{
                                                    .model        = attachment.model,
                                                    .scale        = scale,
                                                    .fit          = std::nullopt,
                                                    .rest_on_root = false,
                                                    .luminance    = spawn.luminance,
                                                    .collision        = attachment.collision,
                                                    .no_collision     = {},
                                                    .collision_space  = spawn.collision_space,
                                                    .collide_in_world = spawn.collide_in_world,
                                                    .shapes_ship      = spawn.shapes_ship,
                                                    .indoors          = spawn.indoors,
                                                    .order = order_under(spawn.order, kFirstModelChild + at),
                                                    .displays         = attachment.displays,
                                                    .dome             = attachment.dome,
                                                    .glows            = {},
                                                    .moves            = attachment.moves,
                                                    .pilots           = attachment.pilots,
                                                    .attachments      = {},
                                                    .inside           = {},
                                                });
        }

        // Likewise at each marker, but where an attachment went.
        vector<ModelHandle> inside = spawn.inside;
        inside.push_back(spawn.model);
        for (size_t index = 0; index < model.nodes.size(); ++index)
        {
            ModelNode const& node = model.nodes[index];
            if (!node.asset || std::ranges::contains(spawn.attachments, node.name, &ModelSpawn::Attachment::node))
            {
                continue;
            }
            if (std::ranges::contains(inside, node.asset))
            {
                log::warn("scene: the marker %s asks for a model it is inside of; left empty", node.name.c_str());
                continue;
            }
            // What glows there glows there alone, by the marker's name.
            vector<ModelSpawn::HotMaterial> hot;
            for (size_t glow = 0; glow < spawn.glows.size(); ++glow)
            {
                if (!node.name.empty() && spawn.glows[glow].marker == node.name)
                {
                    hot.push_back(spawn.glows[glow]);
                    hot.back().marker.clear();
                    glowing[glow] = 1;
                }
            }
            entt::entity const child = registry.create();
            registry.emplace<Transform>(child, Transform{.parent = nodes[index]});
            registry.emplace<ModelSpawn>(child, ModelSpawn{
                                                    .model            = node.asset,
                                                    .scale            = scale,
                                                    .fit              = std::nullopt,
                                                    .rest_on_root     = false,
                                                    .luminance        = spawn.luminance,
                                                    .collision        = spawn.collision,
                                                    .no_collision     = {},
                                                    .collision_space  = spawn.collision_space,
                                                    .collide_in_world = spawn.collide_in_world,
                                                    .shapes_ship      = spawn.shapes_ship,
                                                    .indoors          = spawn.indoors,
                                                    .order = order_under(spawn.order, kFirstModelChild + index),
                                                    .displays         = {},
                                                    .dome             = nullopt,
                                                    .glows            = std::move(hot),
                                                    .moves            = {},
                                                    .pilots           = false,
                                                    .attachments      = {},
                                                    .inside           = inside,
                                                });
        }

        for (size_t index = 0; index < glowing.size(); ++index)
        {
            ModelSpawn::HotMaterial const& glow = spawn.glows[index];
            if (glowing[index] != 0)
            {
                continue;
            }
            note_mistake(glow.marker.empty() ? "the ship is to glow in the material \"" + glow.material +
                                                   "\", which nothing drawn in its model has"
                                             : "the ship is to glow at \"" + glow.marker +
                                                   "\", where its model asks for no other");
        }
    }
}
