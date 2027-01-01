#include "core/pch.hpp"

#include "game/game_world.hpp"

#include "mods/mod_host.hpp"
#include "render/scene.hpp"
#include "world/transform.hpp"

// What is in the world as a game begins, from the boundary's structs to the
// scene's plans.
namespace encke
{
    namespace
    {
        // The player at this computer, until there are others.
        constexpr u32 kLocalPlayer = 1;

        namespace wire = mods::wire;

        string text(char const* start, i32 length)
        {
            return string{start, static_cast<size_t>(length)};
        }

        ModelSpawn::Collision collision(wire::ColliderKind kind)
        {
            switch (kind)
            {
            case wire::ColliderKind::Triangles:
                return ModelSpawn::Collision::Mesh;
            case wire::ColliderKind::Hulls:
                return ModelSpawn::Collision::Hulls;
            case wire::ColliderKind::None:
                break;
            }
            return ModelSpawn::Collision::None;
        }

        // A camera's pose, whose -Z looks ahead; `back` turns it about, for
        // the sensor, whose +Z does.
        optional<Transform> pose(wire::Viewpoint const* view, bool back)
        {
            if (view == nullptr)
            {
                return nullopt;
            }
            f64vec3 const ahead{view->ahead_x, view->ahead_y, view->ahead_z};
            f64vec3 const up{view->up_x, view->up_y, view->up_z};
            return Transform{.position = f64vec3{view->x, view->y, view->z},
                             .rotation = look_rotation(back ? -ahead : ahead, up)};
        }

        // What the mods add, into the scene.
        class GameWorld final : public mods::World
        {
        public:
            GameWorld(Scene& scene, AssetManager& assets) : scene_{scene}, assets_{assets} {}

            void add_star(wire::StarSpawn const& star) override
            {
                scene_.add_star(f64vec3{star.x, star.y, star.z},
                                Star{.luminous_intensity = star.luminous_intensity,
                                     .colour             = f32vec3{star.red, star.green, star.blue}},
                                star.radius, star.surface_gravity);
            }

            void add_body(wire::BodySpawn const& body) override
            {
                BodyPlan plan{
                    .position        = f64vec3{body.x, body.y, body.z},
                    .path            = nullopt,
                    .radius         = body.radius,
                    .surface_gravity = body.surface_gravity,
                    .colour          = f32vec3{body.red, body.green, body.blue},
                    .roughness       = body.roughness,
                    .sky_fill        = body.sky_fill,
                    .segments        = static_cast<u32>(body.segments),
                    .atmosphere      = nullopt,
                };
                if (wire::OrbitSpawn const* const orbit = body.orbit)
                {
                    plan.path = BodyPlan::Path{
                        .around = orbit->around,
                        .orbit  = KeplerOrbit{.half_axis    = orbit->half_axis,
                                              .eccentricity = orbit->eccentricity,
                                              .lowest       = f64vec3{orbit->lowest_x, orbit->lowest_y, orbit->lowest_z},
                                              .onward       = f64vec3{orbit->onward_x, orbit->onward_y, orbit->onward_z},
                                              .mean         = orbit->mean,
                                              .rate         = orbit->rate},
                        .reach  = orbit->reach,
                    };
                }
                if (wire::AtmosphereSpawn const* const air = body.atmosphere)
                {
                    plan.atmosphere = Atmosphere{
                        .height                = air->height,
                        .rayleigh_scattering   = f32vec3{air->rayleigh_red, air->rayleigh_green, air->rayleigh_blue},
                        .rayleigh_scale_height = air->rayleigh_scale_height,
                        .mie_scattering        = f32vec3{air->mie_scattering},
                        .mie_absorption        = f32vec3{air->mie_absorption},
                        .mie_scale_height      = air->mie_scale_height,
                        .mie_g                 = air->mie_g,
                        .ozone_absorption      = f32vec3{air->ozone_red, air->ozone_green, air->ozone_blue},
                        .ozone_peak            = air->ozone_peak,
                        .ozone_width           = air->ozone_width,
                    };
                }
                scene_.add_body(assets_, plan);
            }

            void add_ship(wire::ShipSpawn const& ship) override
            {
                ShipPlan plan{
                    .id        = ship.id,
                    .players   = ship.owner == kLocalPlayer,
                    .flown     = ship.flown,
                    .around    = ship.around,
                    .position  = f64vec3{ship.x, ship.y, ship.z},
                    .rotation  = f64quat{ship.rotation_w, ship.rotation_x, ship.rotation_y, ship.rotation_z},
                    .velocity  = f64vec3{ship.velocity_x, ship.velocity_y, ship.velocity_z},
                    .spin      = f64vec3{ship.spin_x, ship.spin_y, ship.spin_z},
                    .mass      = ship.mass,
                    .luminance = ship.luminance,
                    .models    = {},
                    .pilot_eye = pose(ship.pilot_eye, false),
                    .sensor    = pose(ship.sensor, true),
                    .lights    = {},
                    .displays  = {},
                    .domes     = {},
                    .pilot_model = ship.pilot_model >= 0 ? optional{static_cast<size_t>(ship.pilot_model)} : nullopt,
                    .glows       = {},
                    .moves       = {},
                    .plumes      = {},
                };
                for (wire::ShipMove const& move : span{ship.moves, static_cast<size_t>(ship.move_count)})
                {
                    plan.moves.push_back(ShipPlan::Move{
                        .model   = static_cast<size_t>(move.model),
                        .part    = text(move.part, move.part_length),
                        .carrier = text(move.carrier, move.carrier_length),
                    });
                }
                for (wire::ShipPlume const& plume : span{ship.plumes, static_cast<size_t>(ship.plume_count)})
                {
                    plan.plumes.push_back(ShipPlan::Exhaust{
                        .position  = f64vec3{plume.x, plume.y, plume.z},
                        .along     = f64vec3{plume.along_x, plume.along_y, plume.along_z},
                        .radius    = plume.radius,
                        .length    = plume.length,
                        .luminance = plume.luminance,
                        .light     = plume.light,
                    });
                }
                for (wire::ShipGlow const& glow : span{ship.glows, static_cast<size_t>(ship.glow_count)})
                {
                    plan.glows.push_back(ShipPlan::HotMaterial{
                        .model     = static_cast<size_t>(glow.model),
                        .material  = text(glow.material, glow.material_length),
                        .marker    = text(glow.marker, glow.marker_length),
                        .luminance = glow.luminance,
                    });
                }
                for (wire::ShipDome const& dome : span{ship.domes, static_cast<size_t>(ship.dome_count)})
                {
                    plan.domes.push_back(static_cast<size_t>(dome.model));
                }
                for (wire::ShipDisplay const& display : span{ship.displays, static_cast<size_t>(ship.display_count)})
                {
                    plan.displays.push_back(ShipPlan::Display{
                        .name   = text(display.name, display.name_length),
                        .model  = static_cast<size_t>(display.model),
                        .screen = text(display.screen, display.screen_length),
                        .size   = f32vec2{display.width, display.height},
                    });
                }
                for (wire::ShipLight const& light : span{ship.lights, static_cast<size_t>(ship.light_count)})
                {
                    plan.lights.push_back(ShipPlan::Lamp{
                        .position  = f64vec3{light.x, light.y, light.z},
                        .colour    = f32vec3{light.red, light.green, light.blue},
                        .intensity = light.intensity,
                        .radius    = light.radius,
                        .indoors   = light.indoors,
                    });
                }
                for (wire::ShipModel const& model : span{ship.models, static_cast<size_t>(ship.model_count)})
                {
                    plan.models.push_back(ShipPlan::Model{
                        .file      = text(model.file, model.file_length),
                        .position  = f64vec3{model.x, model.y, model.z},
                        .indoors   = model.indoors,
                        .collision = collision(model.collider),
                        .on        = model.on >= 0 ? optional{static_cast<size_t>(model.on)} : nullopt,
                        .node      = text(model.node, model.node_length),
                    });
                }
                scene_.add_ship(assets_, plan);
            }

            bool on_ground(wire::GroundPose& pose) override
            {
                optional<Transform> const place = scene_.on_ground(f64vec3{pose.x, pose.y, pose.z});
                if (!place.has_value())
                {
                    return false;
                }
                pose = wire::GroundPose{
                    .x          = place->position.x,
                    .y          = place->position.y,
                    .z          = place->position.z,
                    .rotation_w = place->rotation.w,
                    .rotation_x = place->rotation.x,
                    .rotation_y = place->rotation.y,
                    .rotation_z = place->rotation.z,
                };
                return true;
            }

        private:
            Scene&        scene_;
            AssetManager& assets_;
        };
    }

    bool fill_scene(Scene& scene, AssetManager& assets, mods::ModHost const& mods, string_view name)
    {
        GameWorld world{scene, assets};
        return mods.start_sim(name, &world);
    }
}
