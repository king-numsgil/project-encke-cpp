#include "core/pch.hpp"

#include "game/played_game.hpp"

#include "config/physics.hpp"
#include "physics/ship_flight.hpp"
#include "platform/paths.hpp"
#include "render/components.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <limits>
#include <random>
#include <thread>

namespace encke
{
    namespace
    {
        constexpr f64 kHz = 60.0;

        // Of a picture, which only matters to what is off its middle.
        constexpr f64 kAspect = 16.0 / 9.0;
    }

    PlayedGame::PlayedGame(optional<string> const& scene, bool examples)
    {
        mods::ModPaths paths = mods::ModPaths::beside_executable();
        if (examples)
        {
            paths.mods = paths.mods.parent_path() / "test-mods" / "game";
        }
        REQUIRE(mods_.start(paths));
        game_.attach(mods_, {});
        bool const made = game_.init(Game::Setup{
            .scene           = SceneKind::Space,
            .workers         = 1,
            .physics_threads = 0,
            .collision_lod   = config::physics().collision_lod,
            .drawn           = false,
        });
        REQUIRE(made);

        // The bindings that ship, for their actions' names.
        REQUIRE(bindings_.load(asset_directory() / "input" / "default.json", {}));
        optional<input::InputMap> map = bindings_.compile();
        REQUIRE(map.has_value());
        auto const found = input::find_engine_actions(*map);
        REQUIRE(found.has_value());
        actions_ = found->first;
        input_.set_map(std::move(*map));
        game_.name_actions(input_.map());

        REQUIRE(game_.start(scene));
        load_models();
        sit_down();
    }

    PlayedGame::~PlayedGame()
    {
        CHECK(mods_.shutdown());
        if (saves_.has_value())
        {
            std::error_code ignored;
            std::filesystem::remove_all(*saves_, ignored);
        }
    }

    void PlayedGame::load_models()
    {
        // Without a step, or how many there were would depend on the disk.
        auto const start = std::chrono::steady_clock::now();
        do
        {
            REQUIRE(std::chrono::steady_clock::now() - start < std::chrono::minutes{2});
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
            game_.load();
            game_.compose(0.0);
            REQUIRE_FALSE(game_.faulted());
        } while (game_.scene.spawning() || !game_.assets.idle());
    }

    void PlayedGame::sit_down()
    {
        REQUIRE(game_.scene.registry.valid(game_.scene.ship));
        seat_.begin(game_.scene.pilot_eye);
    }

    void PlayedGame::frame(u32 presses)
    {
        entt::registry& registry = game_.scene.registry;
        input_.update();
        for (auto const& [action, value] : held_)
        {
            input_.inject(input::ActionId{action}, value);
        }
        seat_.move(game_.scene.pilot_eye);
        seat_.place(registry.get<Transform>(game_.scene.camera), registry.get<Camera>(game_.scene.camera));

        // As the last frame left the view, which is what the pilot saw.
        optional<Pointed> pointed;
        if (auto const* const eye = registry.try_get<WorldTransform>(game_.scene.camera))
        {
            pointed = point_at(registry, ray_through(*eye, registry.get<Camera>(game_.scene.camera), f64vec2{0.5}, kAspect));
        }
        game_.take_input(input_, Game::Player{.in_seat = true,
                                              .pointed = pointed,
                                              .presses = presses,
                                              .scroll  = input_.axis1(actions_.scroll)});
        game_.load();
        game_.step(1.0 / kHz, true);
        game_.compose(0.0);
        game_.draw_pages(1.0 / kHz);

        INFO(mods::ModHost::fault());
        REQUIRE_FALSE(game_.faulted());
    }

    void PlayedGame::frames(u32 count)
    {
        for (u32 index = 0; index < count; ++index)
        {
            frame();
        }
    }

    void PlayedGame::seconds(f64 count)
    {
        frames(static_cast<u32>(std::lround(count * kHz)));
    }

    f64 PlayedGame::until(function<bool()> const& reached, f64 limit)
    {
        u32 taken = 0;
        while (!reached())
        {
            INFO("not reached in " << limit << " s");
            REQUIRE(static_cast<f64>(taken) < limit * kHz);
            frame();
            ++taken;
        }
        return static_cast<f64>(taken) / kHz;
    }

    void PlayedGame::turn(string_view knob, string_view position)
    {
        INFO(knob << " to " << position);
        REQUIRE(mods_.turn_knob(knob, position));
        // One for the command to arrive, and a tick of her systems.
        frames(1 + static_cast<u32>(Game::kSystemTickSteps));
    }

    void PlayedGame::hold(string_view action, f32vec3 value)
    {
        optional<input::ActionId> const id = input_.map().find_action(action);
        INFO(action);
        REQUIRE(id.has_value());
        held_[id->index] = value;
    }

    void PlayedGame::let_go(string_view action)
    {
        optional<input::ActionId> const id = input_.map().find_action(action);
        INFO(action);
        REQUIRE(id.has_value());
        held_.erase(id->index);
    }

    void PlayedGame::touch(f64 left, f64 up)
    {
        seat_.face(glm::radians(left), glm::radians(up));
        frame();
        frame(1);
        frames(static_cast<u32>(Game::kSystemTickSteps));
    }

    void PlayedGame::scroll(f64 left, f64 up, f32 notches)
    {
        seat_.face(glm::radians(left), glm::radians(up));
        frame();
        hold("scroll", f32vec3{notches, 0.0f, 0.0f});
        frame();
        let_go("scroll");
        frames(2);
    }

    void PlayedGame::show(string_view display, string_view page)
    {
        INFO(display << " to " << page);
        REQUIRE(mods_.show_page(display, page));
        frames(2);
    }

    string PlayedGame::text(string_view display) const
    {
        auto const& displays = game_.scene.displays;
        auto const  found    = std::ranges::find(displays, display, &Scene::Display::name);
        INFO(display);
        REQUIRE(found != displays.end());
        span<mods::wire::DisplayFrame const> const frames = game_.pages.frames();
        size_t const                               index  = static_cast<size_t>(found - displays.begin());
        REQUIRE(index < frames.size());
        mods::wire::DisplayFrame const& frame = frames[index];
        return frame.lit ? string{frame.text, static_cast<size_t>(frame.text_length)} : string{};
    }

    void PlayedGame::save()
    {
        if (!saves_.has_value())
        {
            // Tests run beside one another, in processes of their own.
            saves_ = std::filesystem::temp_directory_path() /
                     ("encke-test-saves-" + std::to_string(std::random_device{}()));
            mods_.set_saves(*saves_);
        }
        REQUIRE(game_.save("test", "Test") == mods::SaveResult::Saved);
    }

    void PlayedGame::load()
    {
        REQUIRE(mods_.read_save("test", 0));
        REQUIRE(game_.restart(nullopt));
        load_models();
        sit_down();
    }

    instruments::FlightData PlayedGame::flight() const
    {
        optional<instruments::FlightData> const data = instruments::gather(game_.scene);
        REQUIRE(data.has_value());
        return *data;
    }

    Path PlayedGame::path() const
    {
        instruments::FlightData const now = flight();

        f64 const     mu     = now.body_pull;
        f64 const     far    = glm::length(now.place);
        f64vec3 const spin   = glm::cross(now.place, now.velocity);
        f64vec3 const toward = glm::cross(now.velocity, spin) / mu - now.place / far;

        Path path{.energy = 0.5 * glm::dot(now.velocity, now.velocity) - mu / far, .eccentricity = glm::length(toward)};
        f64 const width = glm::dot(spin, spin) / mu;
        path.lowest     = width / (1.0 + path.eccentricity);
        path.highest    = path.eccentricity < 1.0 ? width / (1.0 - path.eccentricity) : std::numeric_limits<f64>::infinity();
        return path;
    }

    f64vec2 PlayedGame::hull_kelvin() const
    {
        // Her first glow is the skin, whose quarters are a component each.
        f64vec2 range{0.0, std::numeric_limits<f64>::infinity()};
        for (auto const [entity, glow] : game_.scene.registry.view<Glow const>().each())
        {
            if (glow.index == 0)
            {
                for (glm::length_t quarter = 0; quarter < 4; ++quarter)
                {
                    range.x = std::max(range.x, static_cast<f64>(glow.kelvin[quarter]));
                    range.y = std::min(range.y, static_cast<f64>(glow.kelvin[quarter]));
                }
            }
        }
        REQUIRE(range.x > 0.0);
        return range;
    }

    void PlayedGame::power()
    {
        turn("battery", "ON");
        turn("bank_1", "COOL");
        seconds(13.0);
        turn("bank_1", "A");
        turn("avionics_1", "A");
        turn("pilot_mfd_power", "ON");
        turn("pilot_dome_power", "ON");
        for (string_view const bank : {"bank_2", "bank_3", "bank_4"})
        {
            turn(bank, "COOL");
        }
        seconds(13.0);
        turn("bank_2", "A");
        turn("bank_3", "A");
        turn("bank_4", "B");
    }

    void PlayedGame::torch(bool every_pump)
    {
        turn("loop_1", "HEAT");
        turn("loop_2", "HEAT");
        seconds(32.0);
        turn("pump_1", "ON");
        turn("pump_4", "ON");
        if (every_pump)
        {
            turn("pump_2", "ON");
            turn("pump_3", "ON");
        }
        turn("torch_power", "A");
        turn("nozzle_field", "ON");
        turn("pellet_feed", "ON");
        turn("drivers", "WARM");
        turn("ignite", "ON");
        turn("tap", "ON");
        seconds(11.0);
    }
}
