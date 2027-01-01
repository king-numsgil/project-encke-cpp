#include "core/pch.hpp"

#include "render/scene.hpp"

#include "assets/asset_manager.hpp"
#include "core/log.hpp"
#include "physics/components.hpp"
#include "physics/ship_flight.hpp"
#include "render/mesh.hpp"
#include "render/scene_build.hpp"

#include <algorithm>

// What a game puts in the scene, whichever it is: stars, planets and ships. What
// they are comes from the mods, through mods::World.
namespace encke
{
    using namespace scene_build;

    void Scene::build_space(AssetManager& assets)
    {
        begin(assets);
        assembly_lift_.reset();
    }

    void Scene::begin_game()
    {
        // The camera may ride a ship, and outlives it.
        if (camera != entt::null)
        {
            registry.get<Transform>(camera).parent = entt::null;
        }

        // Everything a game made, and all that hangs under it: ships' models.
        vector<entt::entity> going;
        for (entt::entity const entity : registry.view<Transform>())
        {
            // Up to a root, or to a parent with no Transform, which
            // propagate_transforms takes for one.
            for (entt::entity at = entity; registry.valid(at);)
            {
                if (std::ranges::find(made_, at) != made_.end())
                {
                    going.push_back(entity);
                    break;
                }
                Transform const* const transform = registry.try_get<Transform>(at);
                at = transform != nullptr ? transform->parent : entt::entity{entt::null};
            }
        }

        // The last first: entities are given out again in the reverse of the
        // order they went, so the next game's come in the order this one's did,
        // and physics takes shapes in in that order.
        std::ranges::sort(going, std::ranges::greater{}, [](entt::entity e) { return entt::to_entity(e); });
        for (entt::entity const entity : going)
        {
            registry.destroy(entity);
        }
        made_.clear();
        primaries_.clear();
        frame_    = entt::null;
        ship      = entt::null;
        sensor    = entt::null;
        pilot_eye = {};
        ship_id   = 0;
        domes     = 0;
        glows     = 0;
        moves     = 0;
        plumes    = 0;
        eye_mount_ = entt::null;
        displays.clear();
        mistake.clear();
    }

    void Scene::set_lit(span<u8 const> displays_lit, span<u8 const> domes_lit)
    {
        for (auto const [entity, screen] : registry.view<InstrumentScreen>().each())
        {
            screen.lit = screen.index >= displays_lit.size() || displays_lit[screen.index] != 0;
        }
        for (auto const [entity, dome] : registry.view<DomePower>().each())
        {
            dome.lit = dome.index >= domes_lit.size() || domes_lit[dome.index] != 0;
        }
    }

    void Scene::set_glows(span<f32vec4 const> kelvin)
    {
        for (auto const [entity, glow] : registry.view<Glow>().each())
        {
            glow.kelvin = glow.index < kelvin.size() ? kelvin[glow.index] : f32vec4{0.0f};
        }
    }

    Transform Scene::in_ship(entt::entity entity) const
    {
        Transform place;
        for (entt::entity at = entity; at != ship && registry.valid(at);)
        {
            Transform const& step = registry.get<Transform>(at);
            place.position        = step.position + step.rotation * place.position;
            place.rotation        = step.rotation * place.rotation;
            at                    = step.parent;
        }
        return place;
    }

    void Scene::set_moves(span<f32 const> values)
    {
        if (spawning())
        {
            return;
        }
        if (eye_mount_ != entt::null && mount_rest_.parent == entt::null)
        {
            // The first time, with every part as it was modelled.
            mount_rest_        = in_ship(eye_mount_);
            mount_rest_.parent = ship;
            eye_rest_          = pilot_eye;
        }

        auto const value_of = [&](MovingPart const& part) {
            return part.index < values.size() ? static_cast<f64>(values[part.index]) : 0.0;
        };
        // By the joint alone, from rest.
        auto const pose_of = [&](MovingPart const& part) {
            f64 const value = value_of(part);
            return Transform{
                .position = part.slides ? part.position + part.rotation * (part.axis * (value * part.scale)) : part.position,
                .rotation = part.slides ? part.rotation
                                        : part.rotation * glm::angleAxis(glm::radians(value), part.axis),
            };
        };
        for (auto const [entity, part, transform] : registry.view<MovingPart const, Transform>().each())
        {
            Transform               pose = pose_of(part);
            MovingPart const* const carrier =
                part.carrier != entt::null ? registry.try_get<MovingPart>(part.carrier) : nullptr;
            if (carrier != nullptr && value_of(*carrier) != 0.0)
            {
                Transform const now  = pose_of(*carrier);
                f64quat const   turn = now.rotation * glm::conjugate(carrier->rotation);
                pose.position        = now.position + turn * (pose.position - carrier->position);
                pose.rotation        = turn * pose.rotation;
            }
            transform.position = pose.position;
            transform.rotation = pose.rotation;
        }

        if (eye_mount_ == entt::null)
        {
            return;
        }
        Transform const mount = in_ship(eye_mount_);
        pilot_eye             = eye_rest_;
        if (mount.position != mount_rest_.position || mount.rotation != mount_rest_.rotation)
        {
            f64quat const turn = mount.rotation * glm::conjugate(mount_rest_.rotation);
            pilot_eye.position = mount.position + turn * (eye_rest_.position - mount_rest_.position);
            pilot_eye.rotation = glm::normalize(turn * eye_rest_.rotation);
        }
    }

    void Scene::set_plumes(span<f32vec3 const> states)
    {
        for (auto const [entity, plume, light] : registry.view<Plume, Light>().each())
        {
            f32vec3 const state = plume.index < states.size() ? states[plume.index] : f32vec3{0.0f};
            plume.strength      = state.x;
            plume.neon          = state.y;
            plume.pulses        = state.z;
            light.intensity     = plume.light * plume.strength;
            light.colour        = glm::mix(f32vec3{0.62f, 0.80f, 1.0f}, f32vec3{1.0f, 0.42f, 0.16f}, plume.neon);
        }
    }

    void Scene::note_mistake(string const& what)
    {
        log::error("scene: %s", what.c_str());
        if (mistake.empty())
        {
            mistake = what;
        }
    }

    entt::entity Scene::primary_at(i32 index) const
    {
        return index >= 0 ? primaries_.at(static_cast<size_t>(index)) : entt::entity{entt::null};
    }

    void Scene::add_star(f64vec3 const& position, Star const& star, f64 radius, f64 surface_gravity)
    {
        // Not drawn: only its light is.
        entt::entity const entity = registry.create();
        registry.emplace<Transform>(entity, Transform{.position = position});
        registry.emplace<Star>(entity, star);
        registry.emplace<Primary>(entity, Primary{.index           = static_cast<i32>(primaries_.size()),
                                                  .radius          = radius,
                                                  .surface_gravity = surface_gravity});
        primaries_.push_back(entity);
        made_.push_back(entity);
    }

    void Scene::add_body(AssetManager& assets, BodyPlan const& plan)
    {
        auto found = spheres_.find(plan.segments);
        if (found == spheres_.end())
        {
            MeshData data;
            build_sphere(data.vertices, data.indices, plan.segments, plan.segments / 2);
            found = spheres_.emplace(plan.segments, assets.add_mesh("planet", std::move(data))).first;
        }

        f32vec3 const      albedo = srgb_to_linear(plan.colour);
        entt::entity const entity = registry.create();
        Transform          placed{.position = plan.position, .scale = f32vec3{f64vec3{2.0 * plan.radius}}};
        Primary            primary{.index           = static_cast<i32>(primaries_.size()),
                                   .radius          = plan.radius,
                                   .surface_gravity = plan.surface_gravity};
        if (plan.path.has_value())
        {
            placed.parent   = primary_at(plan.path->around);
            placed.position = motion_at(plan.path->orbit, 0.0).position;
            primary.reach   = plan.path->reach;
            primary.orbit   = plan.path->orbit;
        }
        registry.emplace<Transform>(entity, placed);
        registry.emplace<Primary>(entity, primary);
        primaries_.push_back(entity);
        registry.emplace<Renderable>(entity, Renderable{
                                                 .mesh      = found->second,
                                                 .material  = MaterialHandle{},
                                                 .albedo    = albedo,
                                                 .roughness = plan.roughness,
                                                 .emissive  = f32vec3{0.0f},
                                                 .metallic  = 0.0f,
                                             });
        registry.emplace<Body>(entity, Body{
                                           .radius          = plan.radius,
                                           .centre          = f64vec3{0.0},
                                           .ground_albedo   = albedo,
                                           .sky_fill        = plan.sky_fill,
                                           .surface_gravity = plan.surface_gravity,
                                       });
        if (plan.atmosphere.has_value())
        {
            registry.emplace<Atmosphere>(entity, *plan.atmosphere);
        }
        made_.push_back(entity);
    }

    void Scene::add_ship(AssetManager& assets, ShipPlan const& plan)
    {
        // The models that go on others first: they are waited for longest.
        vector<ModelHandle> handles(plan.models.size());
        for (bool const attached : {true, false})
        {
            for (size_t index = 0; index < plan.models.size(); ++index)
            {
                if (plan.models[index].on.has_value() == attached)
                {
                    handles[index] = assets.load_model(plan.models[index].file);
                }
            }
        }

        // The ship is a physics::ShipSpace: in the world a dynamic body, the
        // compound of its models' hull shapes; aboard, a space of its own, whose
        // volume is their `VOL_` shapes, and where their parts collide.
        entt::entity const root = registry.create();
        registry.emplace<Transform>(
            root, Transform{.position = plan.position, .rotation = plan.rotation, .parent = primary_at(plan.around)});
        registry.emplace<physics::ShipSpace>(
            root,
            physics::ShipSpace{.mass = plan.mass, .velocity = plan.velocity, .spin = plan.spin, .id = plan.id});
        if (plan.flown)
        {
            registry.emplace<physics::ShipFlight>(root).id = plan.id;
        }
        made_.push_back(root);

        // The player at this computer is aboard the first ship that is theirs,
        // and only its displays are drawn. By the model each is in.
        bool const                          aboard = plan.players && ship == entt::null;
        vector<vector<ModelSpawn::Display>> screens(plan.models.size());
        if (aboard)
        {
            vector<f32vec2> sizes;
            for (ShipPlan::Display const& display : plan.displays)
            {
                sizes.push_back(display.size);
            }
            vector<optional<instruments::Region>> const regions = instruments::lay_out(sizes);
            for (size_t index = 0; index < plan.displays.size(); ++index)
            {
                ShipPlan::Display const& display = plan.displays[index];
                if (!regions[index].has_value())
                {
                    note_mistake("there is no room to draw the ship's display " + display.name +
                                 ": it has too many, or this one is too wide");
                    continue;
                }
                screens[display.model].push_back(ModelSpawn::Display{.name      = display.name,
                                                                     .screen    = display.screen,
                                                                     .region    = *regions[index],
                                                                     .size      = display.size,
                                                                     .index     = static_cast<u32>(displays.size()),
                                                                     .touchable = display.model == plan.pilot_model});
                displays.push_back(Display{.name = display.name, .region = *regions[index]});
            }
            domes = static_cast<u32>(plan.domes.size());
            glows = static_cast<u32>(plan.glows.size());
            moves = static_cast<u32>(plan.moves.size());
            plumes = static_cast<u32>(plan.plumes.size());
        }
        auto const moves_of = [&](size_t model) {
            vector<ModelSpawn::Move> moving;
            for (size_t move = 0; aboard && move < plan.moves.size(); ++move)
            {
                if (plan.moves[move].model == model)
                {
                    moving.push_back({.part    = plan.moves[move].part,
                                      .carrier = plan.moves[move].carrier,
                                      .index   = static_cast<u32>(move)});
                }
            }
            return moving;
        };
        auto const dome_of = [&](size_t model) -> optional<u32> {
            auto const found = std::ranges::find(plan.domes, model);
            return aboard && found != plan.domes.end() ? optional{static_cast<u32>(found - plan.domes.begin())}
                                                       : nullopt;
        };

        for (size_t index = 0; index < plan.models.size(); ++index)
        {
            ShipPlan::Model const& model = plan.models[index];
            if (model.on.has_value())
            {
                continue;
            }
            ModelSpawn spawning{
                .model            = handles[index],
                .scale            = 1.0,
                .fit              = std::nullopt,
                .rest_on_root     = false,
                .luminance        = plan.luminance,
                .collision        = model.collision,
                .no_collision     = {},
                // Aboard, wherever it is seen from: outside, the ship is its
                // hull shapes.
                .collision_space  = root,
                .collide_in_world = false,
                .shapes_ship      = root,
                .indoors          = model.indoors,
                .order            = (u64{plan.id} << 32u) + index,
                .displays         = screens[index],
                .dome             = dome_of(index),
                .glows            = {},
                .moves            = moves_of(index),
                .pilots           = aboard && plan.pilot_model == index,
                .attachments      = {},
                .inside           = {},
            };
            // How hot another player's ship is does not come here yet.
            for (size_t glow = 0; aboard && glow < plan.glows.size(); ++glow)
            {
                if (plan.glows[glow].model == index)
                {
                    spawning.glows.push_back({.material  = plan.glows[glow].material,
                                              .marker    = plan.glows[glow].marker,
                                              .index     = static_cast<u32>(glow),
                                              .luminance = plan.glows[glow].luminance});
                }
            }
            for (size_t other = index + 1; other < plan.models.size(); ++other)
            {
                if (plan.models[other].on == index)
                {
                    spawning.attachments.push_back({.node      = plan.models[other].node,
                                                    .model     = handles[other],
                                                    .collision = plan.models[other].collision,
                                                    .displays  = screens[other],
                                                    .dome      = dome_of(other),
                                                    .moves     = moves_of(other),
                                                    .pilots    = aboard && plan.pilot_model == other});
                }
            }

            // It goes wherever the ship does.
            entt::entity const child = spawn(model.position, f64quat{1.0, 0.0, 0.0, 0.0}, spawning);
            registry.get<Transform>(child).parent = root;
        }

        for (ShipPlan::Lamp const& lamp : plan.lights)
        {
            entt::entity const entity = registry.create();
            Transform          placed{.position = lamp.position};
            placed.parent = root;
            registry.emplace<Transform>(entity, placed);

            Light& light    = registry.emplace<Light>(entity);
            light.colour    = lamp.colour;
            light.intensity = lamp.intensity;
            light.radius    = lamp.radius;
            light.reach     = lamp.indoors ? Light::Reach::Indoors : Light::Reach::Outdoors;
        }

        // What another ship's engines do does not come here yet, no more than its heat.
        for (size_t index = 0; aboard && index < plan.plumes.size(); ++index)
        {
            ShipPlan::Exhaust const& exhaust = plan.plumes[index];
            f64vec3 const            along   = glm::normalize(exhaust.along);
            f64vec3 const            side    = std::abs(along.y) < 0.9 ? f64vec3{0.0, 1.0, 0.0} : f64vec3{1.0, 0.0, 0.0};
            entt::entity const       entity  = registry.create();
            registry.emplace<Transform>(entity, Transform{.position = exhaust.position,
                                                          .rotation = look_rotation(along, side),
                                                          .parent   = root});
            registry.emplace<Plume>(entity, Plume{.index     = static_cast<u32>(index),
                                                  .radius    = exhaust.radius,
                                                  .length    = exhaust.length,
                                                  .luminance = exhaust.luminance,
                                                  .light     = exhaust.light});
            // It shines every way, and so on the tail around the nozzle. Nothing
            // casts a shadow in it.
            Light& light    = registry.emplace<Light>(entity);
            light.intensity = 0.0f;
            light.radius    = 12.0f * exhaust.radius;
            light.reach     = Light::Reach::Outdoors;
        }

        if (!aboard)
        {
            return;
        }
        ship    = root;
        ship_id = plan.id;
        if (!has_ground())
        {
            registry.emplace<physics::CubeOwner>(root);
        }
        if (plan.pilot_eye.has_value())
        {
            pilot_eye        = *plan.pilot_eye;
            pilot_eye.parent = root;
        }
        else
        {
            pilot_eye = Transform{.parent = root};
        }
        if (plan.sensor.has_value())
        {
            sensor           = registry.create();
            Transform placed = *plan.sensor;
            placed.parent    = root;
            registry.emplace<Transform>(sensor, placed);
            registry.emplace<Camera>(sensor);
        }

        // In space the scene's frame is the ship's, as the game begins.
        if (!has_ground())
        {
            origin_   = plan.position;
            rotation_ = plan.rotation;
            frame_    = primary_at(plan.around);
        }
    }

    void Scene::finish_game()
    {
        if (has_ground())
        {
            return;
        }
        // In space the camera is the game's to place: at the pilot's eyes, or,
        // with no ship to be aboard, at the scene's middle.
        if (camera == entt::null)
        {
            camera = registry.create();
            registry.emplace<Transform>(camera);
            registry.emplace<Camera>(camera);
        }
        start_camera = ship != entt::null ? pilot_eye : Transform{.position = origin_, .rotation = rotation_};
        registry.get<Transform>(camera) = start_camera;
        if (ship == entt::null)
        {
            log::warn("scene: no ship belongs to the player");
        }
    }

    void Scene::add_model(AssetManager& assets, string const& file, f64vec3 const& position, bool indoors)
    {
        made_.push_back(spawn(to_world(position), rotation_,
                              ModelSpawn{
                                  .model            = assets.load_model(file),
                                  .scale            = 1.0,
                                  .fit              = std::nullopt,
                                  .rest_on_root     = false,
                                  .luminance        = 1.0f,
                                  .collision        = ModelSpawn::Collision::None,
                                  .no_collision     = {},
                                  .collision_space  = entt::null,
                                  .collide_in_world = false,
                                  .shapes_ship      = entt::null,
                                  .indoors          = indoors,
                                  .order            = 0,
                                  .displays         = {},
                                  .dome             = nullopt,
                                  .glows            = {},
                                  .moves            = {},
                                  .pilots           = false,
                                  .attachments      = {},
                                  .inside           = {},
                              }));
        registry.get<Transform>(made_.back()).parent = frame_;
    }

    void Scene::add_spot(f64vec3 const& position, f64vec3 const& target, f32vec3 const& colour, f32 intensity,
                         f64 angle, f32 radius)
    {
        // Full brightness out to four fifths of the cone.
        f64 const          outer  = angle * kPi / 180.0;
        entt::entity const entity = registry.create();
        registry.emplace<Transform>(entity, Transform{
                                                .position = to_world(position),
                                                .rotation = rotation_ * look_rotation(target - position,
                                                                                      f64vec3{0.0, 1.0, 0.0}),
                                                .parent   = frame_,
                                            });
        registry.emplace<Light>(entity, Light{
                                            .colour       = srgb_to_linear(colour),
                                            .intensity    = intensity,
                                            .radius       = radius,
                                            .cos_inner    = static_cast<f32>(std::cos(0.8 * outer)),
                                            .cos_outer    = static_cast<f32>(std::cos(outer)),
                                            .casts_shadow = true,
                                            .shadow_range = 1'000.0,
                                        });
        made_.push_back(entity);
    }

    optional<Transform> Scene::on_ground(f64vec3 const& place) const
    {
        if (!has_ground())
        {
            return nullopt;
        }
        return Transform{.position = to_world(grounded(place)), .rotation = rotation_};
    }
}
