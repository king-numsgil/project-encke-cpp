#include "core/pch.hpp"

#include "app.hpp"

#include "core/log.hpp"
#include "platform/paths.hpp"
#include "platform/user_directory.hpp"

// The bindings, which contexts are on, and what the engine's actions do.
namespace encke
{
    void App::on_debug_key(u32 key)
    {
        if (key < kShadingModeCount)
        {
            renderer_.set_debug_view(static_cast<DebugView>(key));
            log::info("debug view: %s", debug_view_name(renderer_.debug_view()));
            return;
        }

        u32 const window = key - kShadingModeCount;
        debug_windows_[window] = !debug_windows_[window];

        // Asking for a window is asking to see it, so a hidden UI comes back.
        if (debug_windows_[window])
        {
            show_ui_ = true;
        }
    }

    void App::set_looking(bool looking)
    {
        if (looking == looking_)
        {
            return;
        }

        looking_ = looking;
        window_.set_relative_mouse(looking);
        ui_.set_input_blocked(looking);
    }

    void App::capture_mouse()
    {
        // Held in either movement, as in any first-person game; Alt lets go
        // of it for the UI until pressed again, and losing focus lets go
        // until the window has it back. The menu is for the mouse.
        set_looking(focused_ && !mouse_free_ && !menu_.open());
    }

    bool App::load_input()
    {
        // A scenario runs the repo's bindings alone: what a user has bound
        // must not change what it captures. With no path, the user's layer
        // is empty and cannot be saved.
        std::filesystem::path const defaults = asset_directory() / "input" / "default.json";
        std::filesystem::path const user =
            runner_.empty() ? user_directory() / "input.json" : std::filesystem::path{};
        return bindings_.load(defaults, user) && apply_bindings();
    }

    bool App::apply_bindings()
    {
        applied_revision_ = bindings_.revision();
        optional<input::InputMap> map = bindings_.compile();
        if (!map.has_value())
        {
            return false;
        }

        // Every id looked up in the new map before it replaces the old, so a
        // failure leaves the engine running what it had.
        auto const found = input::find_engine_actions(*map);
        if (!found.has_value())
        {
            return false;
        }

        log::info("input: %zu actions in %zu contexts", map->actions.size(), map->contexts.size());
        input_.set_map(std::move(*map));
        actions_  = found->first;
        contexts_ = found->second;
        game_.name_actions(input_.map());
        enable_contexts(runner_.running());
        return true;
    }

    void App::enable_contexts(bool scripted)
    {
        input_.set_enabled(contexts_.engine, true);
        input_.set_enabled(contexts_.debug, !scripted);
        // Every context the engine does not know is off, but the one the
        // input window previews while it is open.
        optional<string> const preview =
            show_ui_ && show_input_window_ ? input_window_.preview_context() : nullopt;
        optional<input::ContextId> const previewed =
            preview.has_value() ? input_.map().find_context(*preview) : nullopt;
        // Set once each: a change is what makes the system rebuild.
        vector<bool> wanted(input_.map().contexts.size(), false);
        wanted[contexts_.engine.index]  = true;
        wanted[contexts_.debug.index]   = !scripted;
        wanted[contexts_.on_foot.index] = looking_ && movement_ == Movement::Walk;
        wanted[contexts_.jetpack.index] = looking_ && movement_ == Movement::Jetpack;
        wanted[contexts_.seat.index]    = looking_ && movement_ == Movement::Seat;
        // Whether or not the mouse is held: freeing it for the UI, or losing
        // focus, must not drop the throttle. Nor must the menu, but at startup,
        // over a ship that is nobody's yet.
        wanted[contexts_.ship.index] = !scripted && movement_ == Movement::Seat && !choosing();
        if (previewed.has_value())
        {
            wanted[previewed->index] = true;
        }
        for (u32 index = 0; index < wanted.size(); ++index)
        {
            input_.set_enabled(input::ContextId{index}, wanted[index]);
        }
    }

    optional<Pointed> App::pointed_at() const
    {
        if (movement_ != Movement::Seat || choosing())
        {
            return nullopt;
        }

        // With the middle of the view while the mouse turns the head, and
        // with its cursor while it is let go, unless the UI has it. A scenario
        // has no mouse.
        f64vec2 at{0.5};
        if (!looking_ && !runner_.running())
        {
            optional<f64vec2> const cursor = window_.cursor();
            if (!cursor.has_value() || !focused_ || ui_.wants_mouse())
            {
                return nullopt;
            }
            at = *cursor;
        }

        // As the last frame was drawn: what the player saw when they pressed.
        auto const* const eye = scene_.registry.try_get<WorldTransform>(scene_.camera);
        if (eye == nullptr)
        {
            return nullopt;
        }
        VkExtent2D const extent = swapchain_.extent();
        f64 const        aspect = static_cast<f64>(extent.width) / static_cast<f64>(extent.height);
        return point_at(scene_.registry, ray_through(*eye, scene_.registry.get<Camera>(scene_.camera), at, aspect));
    }

    void App::handle_engine_actions()
    {
        if (input_.fired(actions_.toggle_ui))
        {
            show_ui_ = !show_ui_;
        }

        if (input_.fired(actions_.free_mouse))
        {
            mouse_free_ = !mouse_free_;
        }

        // Asking for the window is asking to see it, as with the debug
        // windows, and to use it: the mouse is let go.
        if (input_.fired(actions_.toggle_input_window))
        {
            show_input_window_ = !show_input_window_;
            if (show_input_window_)
            {
                show_ui_    = true;
                mouse_free_ = true;
            }
        }

        if (input_.fired(actions_.freeze_terrain))
        {
            terrain_.set_frozen(!terrain_.frozen());
            frozen_pose_ = terrain_.frozen() ? optional<scenario::Camera>{camera_step()} : nullopt;
            log::info("terrain: %s", terrain_.frozen() ? "frozen" : "thawed");
        }

        // The pose as scenario steps, on the clipboard and in the log.
        // Frozen, they settle where the terrain froze, freeze it and move
        // to the camera, so the octree shows what was on screen.
        if (input_.fired(actions_.copy_camera))
        {
            string const current = scenario::to_json(camera_step());
            string const text =
                frozen_pose_.has_value()
                    ? scenario::to_json(*frozen_pose_) + ",\n" + scenario::to_json(scenario::Settle{}) + ",\n" +
                          scenario::to_json(scenario::FreezeTerrain{}) + ",\n" + current + ","
                    : current + ",";
            SDL_SetClipboardText(text.c_str());
            log::info("camera:\n%s", text.c_str());
        }

        if (input_.fired(actions_.toggle_jetpack))
        {
            set_movement(movement_ == Movement::Jetpack ? home_movement() : Movement::Jetpack);
        }

        if (input_.fired(actions_.cycle_wireframe))
        {
            auto const next =
                static_cast<Wireframe>((static_cast<u32>(renderer_.wireframe()) + 1u) % kWireframeCount);
            renderer_.set_wireframe(next);
            log::info("wireframe: %s", wireframe_name(next));
        }
        if (input_.fired(actions_.toggle_collision))
        {
            show_collision_ = !show_collision_;
        }
        if (input_.fired(actions_.toggle_octree))
        {
            show_octree_ = !show_octree_;
        }

        if (input_.fired(actions_.cycle_tonemap))
        {
            auto const next = static_cast<Tonemap>((static_cast<u32>(renderer_.tonemap()) + 1u) % kTonemapCount);
            renderer_.set_tonemap(next);
            log::info("tonemap: %s", tonemap_name(next));
        }

        for (u32 key = 0; key < kDebugKeyCount; ++key)
        {
            if (input_.fired(actions_.debug[key]))
            {
                on_debug_key(key);
            }
        }
    }
}
