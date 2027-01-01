#include "core/pch.hpp"

#include "game/game.hpp"

#include "config/physics.hpp"
#include "config/terrain.hpp"
#include "config/terrain_sizes.hpp"
#include "core/log.hpp"
#include "game/game_world.hpp"
#include "input/input_system.hpp"
#include "mods/mod_host.hpp"
#include "physics/ship_flight.hpp"
#include "platform/paths.hpp"
#include "ui/instruments/page_painter.hpp"
#include "world/transform.hpp"

namespace encke
{
    namespace
    {
        // The player at this computer, until there are others.
        constexpr u32 kLocalPlayer = 1;

        terrain::OctreeSettings octree_settings()
        {
            config::Terrain const& tuning = config::terrain();
            return terrain::OctreeSettings{
                .finest_lod   = tuning.finest_lod,
                .split_factor = tuning.split_factor,
                .cull_factor  = tuning.cull_factor,
                .map_layout   = terrain::SurfaceMapLayout{.face = config::kSurfaceMapFace, .border = config::kSurfaceMapBorder},
                .map_lod      = tuning.surface_map_lod,
                .impostor_hysteresis = tuning.impostor_hysteresis,
                .map_cache           = cache_directory(),
            };
        }
    }

    Game::Game() : terrain{octree_settings()} {}

    Game::~Game()
    {
        mods::ModHost::set_fonts(nullptr);
    }

    i32 Game::ModFonts::add(string_view file)
    {
        std::u8string const path{reinterpret_cast<char8_t const*>(file.data()), file.size()};
        optional<u32> const number = fonts_.add(std::filesystem::path{path}, paint::Fonts::Fit{});
        return number.has_value() ? static_cast<i32>(*number) : -1;
    }

    f32 Game::ModFonts::step(i32 font, u32 character)
    {
        return font < 0 ? 0.0f : fonts_.step(character, static_cast<u32>(font));
    }

    void Game::attach(mods::ModHost& mods, function<void()> on_fault)
    {
        mods_     = &mods;
        on_fault_ = std::move(on_fault);
    }

    bool Game::init(Setup const& setup)
    {
        setup_ = setup;
        if (!fonts.init(asset_directory() / "fonts" / "ProggyForever-Regular.ttf"))
        {
            return false;
        }
        mods::ModHost::set_fonts(&mod_fonts_);

        assets.set_textures(setup.drawn);
        assets.start();
        if (setup.scene == SceneKind::Space)
        {
            scene.build_space(assets);
        }
        else
        {
            scene.build_test_planet(assets, config::terrain().finest_lod);
        }

        pool.start(setup.workers, "terrain");
        log::info("worker pool: %u threads", pool.size());

        physics.init(setup.physics_threads, setup.collision_lod);
        physics.set_flight([this](span<physics::ShipStep> ships, u64 step, f64 seconds) {
            step_ships(ships, step, seconds);
        });
        return true;
    }

    void Game::stop()
    {
        if (faulted_)
        {
            return;
        }
        faulted_ = true;
        if (on_fault_)
        {
            on_fault_();
        }
    }

    bool Game::stop_for_mistake()
    {
        if (scene.mistake.empty())
        {
            return false;
        }
        // No exception of .NET's, but it is a mod's fault all the same.
        mods::engine_api().fault(scene.mistake.data(), static_cast<i32>(scene.mistake.size()));
        stop();
        return true;
    }

    bool Game::start(optional<string> const& name)
    {
        scene.begin_game();
        bool const built =
            fill_scene(scene, assets, *mods_, name.has_value() ? string_view{*name} : encke::name(setup_.scene));
        // Whatever there is of it, or there is no camera to report with.
        scene.finish_game();
        vector<string> images;
        if (!built || !mods_->start_client(scene.ship_id, instruments::Pages::displays(scene), &images))
        {
            stop();
            return false;
        }
        page_images.clear();
        for (string const& file : images)
        {
            page_images.push_back(assets.load_image(file));
        }
        if (stop_for_mistake())
        {
            return false;
        }

        // The physics takes in what stands still, from world transforms the
        // first frame has not composed yet; models' parts follow as they spawn.
        scene.compose();
        physics.add_static_colliders(scene.registry);
        return true;
    }

    bool Game::restart(optional<string> const& name)
    {
        // The spawned bodies gone, then a new game, whose ships are where they
        // start, taken in again with the scene. The ground is built again
        // around what needs it.
        physics.rebuild(scene.registry, pool);
        for (entt::entity const entity : spawned)
        {
            if (scene.registry.valid(entity))
            {
                scene.registry.destroy(entity);
            }
        }
        spawned.clear();
        bool const begun = start(name);
        scene.registry.get<Transform>(scene.camera) = scene.start_camera;
        return begun;
    }

    mods::SaveResult Game::save(string_view folder, string_view name)
    {
        vector<physics::ShipStep> const ships  = physics.ships(scene.registry);
        mods::SaveResult const          result = mods_->save(
            wire_step(ships, physics.steps(), 1.0 / config::physics().step_hz), folder, name);
        if (result == mods::SaveResult::Faulted)
        {
            stop();
        }
        return result;
    }

    void Game::name_actions(input::InputMap const& map)
    {
        vector<mods::wire::ActionName> names;
        for (input::Action const& action : map.actions)
        {
            names.push_back({.name = action.name.data(), .name_length = static_cast<i32>(action.name.size())});
        }
        mods_->set_actions(names);
    }

    void Game::take_input(input::InputSystem const& input, Player const& player)
    {
        if (faulted_)
        {
            return;
        }
        size_t const count = input.map().actions.size();
        action_values_.resize(count);
        for (u32 index = 0; index < count; ++index)
        {
            input::ActionState const& state = input.state(input::ActionId{index});
            action_values_[index]           = mods::wire::ActionValue{
                          .x      = state.value.x,
                          .y      = state.value.y,
                          .z      = state.value.z,
                          .fired  = state.fired,
                          .active = state.active,
            };
        }
        physics::ShipFlight const* const flight =
            scene.registry.valid(scene.ship) ? scene.registry.try_get<physics::ShipFlight>(scene.ship) : nullptr;
        f32vec2 on{0.0f};
        if (player.pointed.has_value())
        {
            // Its UVs, in the units its page is drawn in.
            instruments::Region const& region = scene.displays[player.pointed->display].region;
            on = player.pointed->at * f32vec2{static_cast<f32>(region.width), static_cast<f32>(region.height)} /
                 instruments::display_scale(region);
        }
        if (!mods_->send_input(mods::wire::ClientInput{
                .actions      = action_values_.data(),
                .action_count = static_cast<i32>(count),
                .player       = kLocalPlayer,
                .ship         = flight != nullptr ? flight->id : 0u,
                .in_seat      = flight != nullptr && player.in_seat,
                .pointed      = player.pointed.has_value() ? static_cast<i32>(player.pointed->display) : -1,
                .pointed_x    = on.x,
                .pointed_y    = on.y,
                .presses      = player.presses,
                .scroll       = player.scroll,
            }))
        {
            stop();
        }
    }

    void Game::load()
    {
        assets.update();
        if (!setup_.drawn)
        {
            // Nobody else will take them, and assets are not idle till then.
            assets.take_ready_meshes();
            assets.take_ready_textures();
            assets.take_released_meshes();
        }
        // Finished terrain chunks become meshes here, and the octree picks
        // the chunks this camera wants and swaps them in and out, all
        // before the scene composes world transforms. It reads the
        // camera's world transform from the last update, a frame behind.
        // In space there is none, and its ground textures are not loaded.
        pool.drain();
        if (setup_.scene == SceneKind::Field)
        {
            terrain.update(scene, assets, pool);
        }
    }

    void Game::step(f64 seconds, bool fixed_frame)
    {
        physics.update(scene.registry, pool, seconds, fixed_frame);
    }

    void Game::compose(f64 seconds)
    {
        scene.update(seconds, assets);
        if (stop_for_mistake())
        {
            return;
        }

        // Colliders for model parts spawned by the update, at the world
        // transforms it composed, before the next frame's step. All at
        // once, when the last model is in: made in the batches the files
        // happen to load in, things come to rest a hair apart.
        if (!scene.spawning())
        {
            physics.add_static_colliders(scene.registry);
        }
    }

    void Game::draw_pages(f64 seconds)
    {
        if (pages.update(scene, seconds, *mods_, !assets.idle()) == instruments::Pages::Result::Faulted)
        {
            stop();
        }
    }

    mods::wire::SimStep Game::wire_step(span<physics::ShipStep const> ships, u64 step, f64 seconds)
    {
        ship_steps_.clear();
        for (physics::ShipStep const& ship : ships)
        {
            ship_steps_.push_back(mods::wire::ShipStep{
                .ship           = ship.id,
                .boost          = ship.boost,
                .assist         = ship.assist,
                .around         = ship.around,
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
            .clock      = physics.clock(),
            .ships     = ship_steps_.data(),
            .ship_count = static_cast<i32>(ship_steps_.size()),
        };
    }

    void Game::step_ships(span<physics::ShipStep> ships, u64 step, f64 seconds)
    {
        // The frame may have steps left after the one that threw: the ships
        // coast through those.
        if (faulted_)
        {
            return;
        }
        if (!mods_->step_sim(wire_step(ships, step, seconds)))
        {
            stop();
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
