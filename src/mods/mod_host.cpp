#include "core/pch.hpp"

#include "mods/mod_host.hpp"

#include "core/log.hpp"
#include "mods/dotnet.hpp"
#include "platform/paths.hpp"

#include <cstdlib>
#include <utility>

#include <process.h>   // _cexit

namespace encke::mods
{
    namespace
    {
        using Bootstrap = i32 (*)(wire::BootstrapArguments*);

        // What .NET calls. noexcept, as the table demands: nothing may unwind
        // into .NET's frames.
        void log_line(wire::LogLevel level, char const* text, i32 length) noexcept
        {
            switch (level)
            {
            case wire::LogLevel::Info:
                log::info("%.*s", length, text);
                break;
            case wire::LogLevel::Warn:
                log::warn("%.*s", length, text);
                break;
            case wire::LogLevel::Error:
                log::error("%.*s", length, text);
                break;
            }
        }

        // The first is the one that stopped the game.
        string g_fault;

        void keep_fault(char const* text, i32 length) noexcept
        {
            if (g_fault.empty())
            {
                g_fault.assign(text, static_cast<size_t>(length));
            }
        }

        // Only while start_sim runs, which is when the mods may add to it.
        World* g_world = nullptr;

        void add_star(wire::StarSpawn const* star) noexcept
        {
            if (g_world != nullptr)
            {
                g_world->add_star(*star);
            }
        }

        void add_body(wire::BodySpawn const* body) noexcept
        {
            if (g_world != nullptr)
            {
                g_world->add_body(*body);
            }
        }

        void add_ship(wire::ShipSpawn const* ship) noexcept
        {
            if (g_world != nullptr)
            {
                g_world->add_ship(*ship);
            }
        }

        bool on_ground(wire::GroundPose* pose) noexcept
        {
            return g_world != nullptr && g_world->on_ground(*pose);
        }

        // Only while start_client runs, likewise.
        vector<string>* g_images = nullptr;

        i32 add_image(char const* file, i32 length) noexcept
        {
            if (g_images == nullptr)
            {
                return -1;
            }
            g_images->emplace_back(file, static_cast<size_t>(length));
            return static_cast<i32>(g_images->size()) - 1;
        }

        Fonts* g_fonts = nullptr;

        i32 add_font(char const* file, i32 length) noexcept
        {
            return g_fonts == nullptr ? -1 : g_fonts->add(string_view{file, static_cast<size_t>(length)});
        }

        f32 font_step(i32 font, u32 character) noexcept
        {
            return g_fonts == nullptr ? 0.0f : g_fonts->step(font, character);
        }
    }

    ModPaths ModPaths::beside_executable()
    {
        // Not SDL_GetBasePath: this runs before SDL has its allocator, and SDL
        // would keep the path to free with the other one.
        std::filesystem::path const here = executable_directory();
        return ModPaths{.managed = here / "managed", .mods = here / "mods"};
    }

    wire::EngineApi const& engine_api()
    {
        static constexpr wire::EngineApi kApi{
            .log       = log_line,
            .fault     = keep_fault,
            .add_star  = add_star,
            .add_body  = add_body,
            .add_ship  = add_ship,
            .on_ground = on_ground,
            .add_image = add_image,
            .add_font  = add_font,
            .font_step = font_step,
        };
        return kApi;
    }

    bool ModHost::start(ModPaths const& paths, wire::EngineApi const& engine)
    {
        DotNet const* const dotnet = DotNet::start(paths.managed / "ModHost.dll");
        if (dotnet == nullptr)
        {
            return false;
        }
        void* const bootstrap = dotnet->find(L"Encke.ModHost.Bridge, ModHost", L"Bootstrap");
        if (bootstrap == nullptr)
        {
            return false;
        }

        std::u8string const        mods = paths.mods.u8string();
        wire::BootstrapArguments arguments{
            .version          = wire::kVersion,
            .engine           = &engine,
            .managed          = &managed_,
            .mods_path        = reinterpret_cast<char const*>(mods.data()),
            .mods_path_length = static_cast<i32>(mods.size()),
        };
        switch (bit_cast<Bootstrap>(bootstrap)(&arguments))
        {
        case 0:
            return true;
        case -2:
            log::error("mods: ModHost.dll was not built with this engine");
            return false;
        default:
            log::error("mods: could not load the mods; the lines above say why");
            return false;
        }
    }

    void ModHost::set_actions(span<wire::ActionName const> names) const
    {
        managed_.client_actions(names.data(), static_cast<i32>(names.size()));
    }

    bool ModHost::start_sim(string_view scene, World* world) const
    {
        g_world            = world;
        i32 const started = managed_.sim_start(scene.data(), static_cast<i32>(scene.size()));
        g_world            = nullptr;
        return started == 0;
    }

    void ModHost::set_fonts(Fonts* fonts)
    {
        g_fonts = fonts;
    }

    void ModHost::set_saves(std::filesystem::path const& directory) const
    {
        string const path = utf8(directory);
        managed_.saves_at(path.data(), static_cast<i32>(path.size()));
    }

    vector<Save> ModHost::saves() const
    {
        vector<Save>   saves;
        wire::SaveList list{};
        if (!managed_.save_list(&list))
        {
            return saves;
        }
        auto const text = [](char const* start, i32 length) { return string{start, static_cast<size_t>(length)}; };
        for (wire::SaveInfo const& save : span{list.saves, static_cast<size_t>(list.count)})
        {
            saves.push_back(Save{
                .folder  = text(save.folder, save.folder_length),
                .older   = save.older,
                .name    = text(save.name, save.name_length),
                .when    = text(save.when, save.when_length),
                .problem = text(save.problem, save.problem_length),
                .note    = text(save.note, save.note_length),
            });
        }
        return saves;
    }

    string ModHost::new_universe(string_view name) const
    {
        // Room for a folder's name at its longest, in UTF-8.
        array<char, 512> folder{};
        i32 const        length = managed_.save_new(name.data(), static_cast<i32>(name.size()), folder.data(),
                                                    static_cast<i32>(folder.size()));
        return string{folder.data(), static_cast<size_t>(length)};
    }

    SaveResult ModHost::save(wire::SimStep const& now, string_view folder, string_view name) const
    {
        switch (managed_.save_write(&now, folder.data(), static_cast<i32>(folder.size()), name.data(),
                                    static_cast<i32>(name.size())))
        {
        case 0:
            return SaveResult::Saved;
        case -2:
            return SaveResult::Faulted;
        default:
            return SaveResult::Failed;
        }
    }

    bool ModHost::read_save(string_view folder, i32 older) const
    {
        return managed_.save_read(folder.data(), static_cast<i32>(folder.size()), older);
    }

    void ModHost::forget_save() const
    {
        managed_.save_read("", 0, 0);
    }

    bool ModHost::delete_save(string_view folder) const
    {
        return managed_.save_delete(folder.data(), static_cast<i32>(folder.size()));
    }

    bool ModHost::send_input(wire::ClientInput const& input) const
    {
        return managed_.client_input(&input) == 0;
    }

    bool ModHost::step_sim(wire::SimStep const& step) const
    {
        return managed_.sim_step(&step) == 0;
    }

    bool ModHost::start_client(u32 ship, span<wire::DisplayInfo const> displays, vector<string>* images) const
    {
        g_images          = images;
        i32 const started = managed_.client_start(ship, displays.data(), static_cast<i32>(displays.size()));
        g_images          = nullptr;
        return started == 0;
    }

    bool ModHost::show_page(string_view display, string_view page) const
    {
        return managed_.client_show_page(display.data(), static_cast<i32>(display.size()), page.data(),
                                         static_cast<i32>(page.size()));
    }

    bool ModHost::turn_knob(string_view knob, string_view position) const
    {
        return managed_.client_turn_knob(knob.data(), static_cast<i32>(knob.size()), position.data(),
                                         static_cast<i32>(position.size()));
    }

    bool ModHost::draw_client(wire::ClientFrame const& frame) const
    {
        return managed_.client_frame(&frame) == 0;
    }

    string const& ModHost::fault()
    {
        return g_fault;
    }

    bool ModHost::shutdown()
    {
        return managed_.shutdown == nullptr || managed_.shutdown() == 0;
    }

    void ModHost::exit(int code)
    {
        if (managed_.exit == nullptr)
        {
            std::exit(code);
        }

        // Runs what returning from main would, static destructors and atexit
        // handlers, without ending the process. .NET ends it with ExitProcess,
        // which skips them.
        _cexit();
        managed_.exit(code);

        // Only if .NET's exit failed, which it has logged.
        std::_Exit(code);
    }
}
