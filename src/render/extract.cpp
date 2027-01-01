#include "core/pch.hpp"

#include "render/extract.hpp"

#include "assets/asset_manager.hpp"
#include "core/log.hpp"
#include "physics/components.hpp"
#include "physics/ship_flight.hpp"
#include "config/render.hpp"
#include "config/render_sizes.hpp"
#include "render/scene.hpp"

#include <algorithm>

namespace encke
{
    void extract(Scene const& scene, AssetManager const& assets, RenderList& list)
    {
        list.objects.clear();
        list.lights.clear();
        list.plumes.clear();
        list.ships.clear();
        list.sensor.reset();

        // Per-frame, so once each per run.
        static bool warned_objects = false;
        static bool warned_lights  = false;
        static bool warned_camera  = false;

        entt::registry const& registry = scene.registry;

        if (registry.valid(scene.camera) && registry.all_of<WorldTransform, Camera>(scene.camera))
        {
            WorldTransform const& world = registry.get<WorldTransform>(scene.camera);
            list.camera = CameraView{
                .position    = world.position,
                .orientation = world.rotation,
                .lens        = registry.get<Camera>(scene.camera),
            };
        }
        else if (!warned_camera)
        {
            log::warn("extract: the scene's camera has no Transform or Camera; drawing from "
                      "the last one");
            warned_camera = true;
        }

        if (registry.valid(scene.sensor) && registry.all_of<WorldTransform, Camera>(scene.sensor))
        {
            WorldTransform const&            sensor = registry.get<WorldTransform>(scene.sensor);
            physics::ShipFlight const* const flight = registry.valid(scene.ship)
                                                          ? registry.try_get<physics::ShipFlight>(scene.ship)
                                                          : nullptr;
            list.sensor = SensorFeed{
                .position = sensor.position,
                .rotation = sensor.rotation,
                .lens     = registry.get<Camera>(scene.sensor),
                .velocity = flight != nullptr ? optional<f64vec3>{flight->velocity} : nullopt,
            };
        }

        list.star         = starlight_at(registry, list.camera.position);
        list.surroundings = surroundings_at(registry, list.camera.position);
        list.atmosphere   = atmosphere_at(registry, list.camera.position);

        list.ambient_share = 1.0f;
        list.planet.reset();
        if (list.surroundings.has_value())
        {
            config::Render::Planetshine const& tuning = config::render().planetshine;

            f32 const share = static_cast<f32>(
                glm::smoothstep(tuning.fade_low, tuning.fade_high, list.surroundings->altitude));
            list.ambient_share = 1.0f - share;
            if (share > 0.0f)
            {
                list.planet = planetlight_at(registry, list.camera.position);
            }
            if (list.planet.has_value())
            {
                list.planet->radiance *= share;
                if (list.planet->radiance == f32vec3{0.0f})
                {
                    list.planet.reset();
                }
            }
        }

        for (auto const [entity, world, space] :
             registry.view<WorldTransform const, physics::ShipSpace const>().each())
        {
            list.ships.push_back(
                RenderShip{.entity = entity, .position = world.position, .rotation = world.rotation});
        }

        // The ship at the root of whatever an entity hangs from.
        auto const ship_of = [&](entt::entity entity) {
            if (list.ships.empty())
            {
                return entt::entity{entt::null};
            }
            while (registry.valid(entity) && !registry.all_of<physics::ShipSpace>(entity))
            {
                Transform const* const transform = registry.try_get<Transform>(entity);
                entity = transform != nullptr ? transform->parent : entt::entity{entt::null};
            }
            return entity;
        };

        for (auto const [entity, world, renderable] :
             registry.view<WorldTransform const, Renderable const>().each())
        {
            if (list.objects.size() == config::kMaxObjects)
            {
                if (!warned_objects)
                {
                    log::warn("extract: more than %u renderables; the rest are not drawn",
                              config::kMaxObjects);
                    warned_objects = true;
                }
                break;
            }

            // A mesh that is not known yet has no size; it draws nothing
            // either until it is.
            MeshAsset const* const mesh   = assets.mesh(renderable.mesh);
            f64vec3 const          min    = mesh != nullptr ? f64vec3{mesh->min} : f64vec3{0.0};
            f64vec3 const          max    = mesh != nullptr ? f64vec3{mesh->max} : f64vec3{0.0};
            f64vec3 const          size   = glm::abs(f64vec3{world.scale});
            f64vec3 const          centre = (min + max) * 0.5;
            f64vec3 const          extent = (max - min) * 0.5;

            Geomorph const* const   geomorph = registry.try_get<Geomorph>(entity);
            BodyMap const* const    body_map = registry.try_get<BodyMap>(entity);
            DomePower const* const  power    = registry.try_get<DomePower>(entity);
            ViewScreen const* const screen   = list.sensor.has_value() && (power == nullptr || power->lit)
                                                   ? registry.try_get<ViewScreen>(entity)
                                                   : nullptr;

            Glow const* const       glow    = registry.try_get<Glow>(entity);
            InstrumentScreen const* display = registry.try_get<InstrumentScreen>(entity);
            if (display != nullptr && !display->lit)
            {
                display = nullptr;
            }

            // What moves between a ship and the world is indoors by the space
            // it is in.
            physics::RigidBody const* const body = registry.try_get<physics::RigidBody>(entity);
            bool const indoors = registry.all_of<Indoors>(entity) || (body != nullptr && body->space != entt::null);

            // A body drawn as a plain sphere is as wide as its radius, not as
            // its box's corners, which for a planet reach past what orbits it.
            Body const* const sphere = body_map == nullptr ? registry.try_get<Body>(entity) : nullptr;
            f64 const         reach  = glm::length(extent * size);

            list.objects.push_back(RenderObject{
                .entity        = entity,
                .model         = model_matrix(world),
                .scale         = world.scale,
                .bounds_centre = world.position + world.rotation * (centre * size),
                .bounds_radius = sphere != nullptr ? std::min(reach, sphere->radius) : reach,
                .renderable    = renderable,
                .geomorph      = geomorph != nullptr ? optional<Geomorph>{*geomorph} : nullopt,
                .body_map      = body_map != nullptr ? optional<BodyMap>{*body_map} : nullopt,
                .screen        = screen != nullptr ? optional<ViewScreen>{*screen} : nullopt,
                .indoors       = indoors,
                .display       = display != nullptr ? optional<InstrumentScreen>{*display} : nullopt,
                .glow          = glow != nullptr ? optional<Glow>{*glow} : nullopt,
                .ship          = ship_of(entity),
            });
        }

        for (auto const [entity, world, light] : registry.view<WorldTransform const, Light const>().each())
        {
            if (!scene.lamps)
            {
                break;
            }
            if (light.intensity <= 0.0f)
            {
                continue;   // an engine that is out
            }
            if (list.lights.size() == config::kMaxLights)
            {
                if (!warned_lights)
                {
                    log::warn("extract: more than %u lights; the rest are not lit",
                              config::kMaxLights);
                    warned_lights = true;
                }
                break;
            }

            list.lights.push_back(RenderLight{
                .position  = world.position,
                .direction = forward(world.rotation),
                .light     = light,
            });
        }

        for (auto const [entity, world, plume, light] :
             registry.view<WorldTransform const, Plume const, Light const>().each())
        {
            if (plume.strength > 0.0f && list.plumes.size() < config::kMaxPlumes)
            {
                list.plumes.push_back(RenderPlume{.position  = world.position,
                                                  .direction = forward(world.rotation),
                                                  .colour    = light.colour,
                                                  .plume     = plume});
            }
        }
    }
}
