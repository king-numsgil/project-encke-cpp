#include "core/pch.hpp"

#include "app.hpp"

#include "mods/mod_host.hpp"
#include "physics/ship_flight.hpp"
#include "ui/instruments/page_painter.hpp"
#include "world/transform.hpp"

// What passes between the engine and the mods: what is in the world as a game
// begins, and in each frame the player's input before the physics, and every
// step of the simulation. The displays' pages are Instruments', and a mod's
// exception is app_crash.cpp's.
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
                                     .colour             = f32vec3{star.red, star.green, star.blue}});
            }

            void add_body(wire::BodySpawn const& body) override
            {
                BodyPlan plan{
                    .position        = f64vec3{body.x, body.y, body.z},
                    .radius          = body.radius,
                    .surface_gravity = body.surface_gravity,
                    .colour          = f32vec3{body.red, body.green, body.blue},
                    .roughness       = body.roughness,
                    .sky_fill        = body.sky_fill,
                    .segments        = static_cast<u32>(body.segments),
                    .atmosphere      = nullopt,
                };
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
                };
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

    bool App::start_game(optional<string> const& scene)
    {
        GameWorld world{scene_, assets_};
        scene_.begin_game();
        bool const built = mods_->start_sim(scene.has_value() ? string_view{*scene} : name(scene_kind_), &world);
        // Whatever there is of it, or there is no camera to report with.
        scene_.finish_game();
        if (!built || !mods_->start_client(scene_.ship_id, instruments::Instruments::displays(scene_)))
        {
            stop_for_fault();
            return false;
        }
        if (stop_for_mistake())
        {
            return false;
        }

        // The physics takes in what stands still, from world transforms the
        // first frame has not composed yet; models' parts follow as they spawn.
        propagate_transforms(scene_.registry);
        physics_.add_static_colliders(scene_.registry);
        return true;
    }

    void App::name_actions()
    {
        vector<mods::wire::ActionName> names;
        for (input::Action const& action : input_.map().actions)
        {
            names.push_back({.name = action.name.data(), .name_length = static_cast<i32>(action.name.size())});
        }
        mods_->set_actions(names);
    }

    void App::send_input()
    {
        if (faulted_)
        {
            return;
        }
        size_t const count = input_.map().actions.size();
        action_values_.resize(count);
        for (u32 index = 0; index < count; ++index)
        {
            input::ActionState const& state = input_.state(input::ActionId{index});
            action_values_[index]           = mods::wire::ActionValue{
                          .x      = state.value.x,
                          .y      = state.value.y,
                          .z      = state.value.z,
                          .fired  = state.fired,
                          .active = state.active,
            };
        }
        physics::ShipFlight const* const flight = scene_.registry.valid(scene_.ship)
                                                      ? scene_.registry.try_get<physics::ShipFlight>(scene_.ship)
                                                      : nullptr;
        optional<Pointed> const pointed = pointed_at();
        f32vec2                 on{0.0f};
        if (pointed.has_value())
        {
            // Its UVs, in the units its page is drawn in.
            instruments::Region const& region = scene_.displays[pointed->display].region;
            on = pointed->at * f32vec2{static_cast<f32>(region.width), static_cast<f32>(region.height)} /
                 instruments::display_scale(region);
        }
        if (!mods_->send_input(mods::wire::ClientInput{
                .actions      = action_values_.data(),
                .action_count = static_cast<i32>(count),
                .player       = kLocalPlayer,
                .ship         = flight != nullptr ? flight->id : 0u,
                .in_seat      = flight != nullptr && movement_ == Movement::Seat,
                .pointed      = pointed.has_value() ? static_cast<i32>(pointed->display) : -1,
                .pointed_x    = on.x,
                .pointed_y    = on.y,
                .presses      = input_.fired(actions_.press),
            }))
        {
            stop_for_fault();
        }
    }

    mods::wire::SimStep App::wire_step(span<physics::ShipStep const> ships, u64 step, f64 seconds)
    {
        ship_steps_.clear();
        for (physics::ShipStep const& ship : ships)
        {
            ship_steps_.push_back(mods::wire::ShipStep{
                .ship           = ship.id,
                .boost          = ship.boost,
                .assist         = ship.assist,
                .position_x     = ship.position.x,
                .position_y     = ship.position.y,
                .position_z     = ship.position.z,
                .velocity_x     = ship.velocity.x,
                .velocity_y     = ship.velocity.y,
                .velocity_z     = ship.velocity.z,
                .rotation_w     = ship.rotation.w,
                .rotation_x     = ship.rotation.x,
                .rotation_y     = ship.rotation.y,
                .rotation_z     = ship.rotation.z,
                .spin_x         = ship.spin.x,
                .spin_y         = ship.spin.y,
                .spin_z         = ship.spin.z,
                .acceleration_x = 0.0,
                .acceleration_y = 0.0,
                .acceleration_z = 0.0,
                .throttle       = ship.throttle,
            });
        }
        return mods::wire::SimStep{
            .number     = step,
            .seconds    = seconds,
            .ships      = ship_steps_.data(),
            .ship_count = static_cast<i32>(ship_steps_.size()),
        };
    }

    void App::step_simulation(span<physics::ShipStep> ships, u64 step, f64 seconds)
    {
        // The frame may have steps left after the one that threw: the ships
        // coast through those.
        if (faulted_)
        {
            return;
        }
        if (!mods_->step_sim(wire_step(ships, step, seconds)))
        {
            stop_for_fault();
            return;
        }
        for (size_t index = 0; index < ships.size(); ++index)
        {
            mods::wire::ShipStep const& from = ship_steps_[index];
            physics::ShipStep&          to   = ships[index];
            to.spin         = f64vec3{from.spin_x, from.spin_y, from.spin_z};
            to.acceleration = f64vec3{from.acceleration_x, from.acceleration_y, from.acceleration_z};
            to.throttle     = from.throttle;
            to.boost        = from.boost;
            to.assist       = from.assist;
        }
    }
}
