#include "core/pch.hpp"

#include "app.hpp"

#include "core/log.hpp"
#include "mods/mod_host.hpp"
#include "platform/user_directory.hpp"

#include <algorithm>

// Universes: saving the one being played, loading and beginning others, and
// what the menu asks. What is in a save is the mods' and .NET's: docs/saves.md.
namespace encke
{
    void App::begin_menu()
    {
        saves_games_ = runner_.empty() && scene_kind_ == SceneKind::Space;
        if (saves_games_)
        {
            mods_->set_saves(user_directory() / "saves");
            menu_.show(mods_->saves());
        }
    }

    bool App::choosing() const
    {
        return menu_.open() && !universe_.has_value();
    }

    void App::toggle_menu()
    {
        if (!menu_.open())
        {
            menu_.show(mods_->saves());
        }
        else if (universe_.has_value())
        {
            // At startup there is nothing to go back to.
            resume();
        }
    }

    void App::resume()
    {
        menu_.hide();
        leave_anyway_ = false;
    }

    bool App::new_game(optional<string> const& scene)
    {
        if (movement_ != Movement::Jetpack)
        {
            set_movement(Movement::Jetpack);
        }
        return game_.restart(scene);
    }

    bool App::save_universe()
    {
        since_save_ = 0.0;
        if (game_.save(universe_->folder, universe_->name) != mods::SaveResult::Saved)
        {
            return false;
        }
        leave_anyway_ = false;
        return true;
    }

    bool App::leave_universe()
    {
        // After a mod threw there is nothing to be trusted with.
        if (!universe_.has_value() || game_.faulted() || leave_anyway_)
        {
            return true;
        }
        if (save_universe())
        {
            return true;
        }
        leave_anyway_ = true;
        menu_.show(mods_->saves());
        menu_.say("The universe could not be saved; the log says why. Do that again to leave it anyway, and lose what "
                  "came since the last save.");
        return false;
    }

    bool App::load_universe(string const& folder, i32 older)
    {
        // Read before the one being played is saved: that may be the same one,
        // whose older saves move along.
        if (!mods_->read_save(folder, older))
        {
            menu_.show(mods_->saves());
            menu_.say("That save could not be loaded; the log says why.");
            return false;
        }
        if (!leave_universe())
        {
            mods_->forget_save();
            return false;
        }
        // The last save may be the one that does not read.
        vector<mods::Save> const saves = mods_->saves();
        auto const named = std::ranges::find_if(saves, [&](mods::Save const& save) {
            return save.folder == folder && save.problem.empty();
        });
        string const name = named != saves.end() ? named->name : folder;
        if (new_game(nullopt))
        {
            enter_universe(Universe{.folder = folder, .name = name});
        }
        return true;
    }

    void App::create_universe(string const& name)
    {
        string const folder = mods_->new_universe(name);
        if (folder.empty())
        {
            menu_.say("That name will not do.");
            return;
        }
        if (!leave_universe() || !new_game(nullopt))
        {
            return;
        }
        enter_universe(Universe{.folder = folder, .name = name});

        // So that it is there from the start, and a disk that is full or
        // locked says so now.
        if (!save_universe() && !game_.faulted())
        {
            menu_.show(mods_->saves());
            menu_.say("The new universe could not be saved; the log says why.");
        }
    }

    void App::enter_universe(Universe universe)
    {
        universe_   = std::move(universe);
        since_save_ = 0.0;
        resume();
        set_movement(home_movement());

        // Nothing on screen carries over.
        renderer_.reset_taa();
    }

    bool App::act_on(UniverseMenu::Request const& request)
    {
        using Kind = UniverseMenu::Request::Kind;
        switch (request.kind)
        {
        case Kind::Resume:
            resume();
            break;
        case Kind::Load:
            load_universe(request.folder, request.older);
            break;
        case Kind::New:
            create_universe(request.name);
            break;
        case Kind::Save:
        {
            bool const saved = save_universe();
            menu_.show(mods_->saves());
            menu_.say(saved ? "Saved." : "The universe could not be saved; the log says why.", !saved);
            break;
        }
        case Kind::Delete:
        {
            bool const deleted = mods_->delete_save(request.folder);
            menu_.show(mods_->saves());
            if (!deleted)
            {
                menu_.say("That universe could not be deleted; the log says why.");
            }
            break;
        }
        case Kind::Quit:
            return !may_quit();
        }
        return true;
    }

    bool App::may_quit()
    {
        if (!leave_universe())
        {
            return false;
        }
        universe_.reset();
        return true;
    }

    void App::autosave(f64 seconds)
    {
        if (!universe_.has_value() || game_.faulted())
        {
            return;
        }
        since_save_ += seconds;
        if (since_save_ >= kAutosaveSeconds)
        {
            // One that fails is in the log, and tried again as late; leaving
            // the universe tells the player.
            save_universe();
        }
    }
}
