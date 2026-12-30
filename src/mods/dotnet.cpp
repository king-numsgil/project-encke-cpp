#include "core/pch.hpp"

#include "mods/dotnet.hpp"

#include "core/log.hpp"
#include "platform/paths.hpp"

#include <charconv>
#include <compare>
#include <system_error>

#ifndef NOMINMAX
#   define NOMINMAX   // libstdc++ defines it already, libc++ does not
#endif
// Lean, or rpcndr.h would come with a global `byte` that collides with ours.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#if !defined(_WIN64)
#   error "x64 Windows is assumed: one calling convention, and wchar_t is UTF-16"
#endif

namespace encke::mods
{
    namespace
    {
        namespace fs = std::filesystem;

        // -- hostfxr's ABI --
        //
        // The part of it used here, from dotnet/runtime's hostfxr.h and
        // coreclr_delegates.h. Their __cdecl and __stdcall are the same thing
        // on x64.

        using Context = void*;

        struct InitializeParameters
        {
            size_t         size;
            wchar_t const* host_path;
            wchar_t const* dotnet_root;
        };

        // The C enum's values.
        enum class Delegate : i32
        {
            GetFunctionPointer = 6,   // .NET 5
            LoadAssembly       = 7,   // .NET 8
        };

        using InitializeFn  = i32 (*)(wchar_t const* runtime_config, InitializeParameters const* parameters,
                                      Context* context);
        using GetDelegateFn = i32 (*)(Context context, Delegate type, void** function);
        using CloseFn       = i32 (*)(Context context);
        using ErrorWriterFn = void (*)(wchar_t const* message);
        using SetErrorWriterFn = ErrorWriterFn (*)(ErrorWriterFn writer);

        // Into the default load context, with what its .deps.json lists
        // found beside it. Runs none of its code.
        using LoadAssemblyFn = i32 (*)(wchar_t const* path, void* load_context, void* reserved);

        using GetFunctionPointerFn = i32 (*)(wchar_t const* type, wchar_t const* method,
                                             wchar_t const* delegate_type, void* load_context,
                                             void* reserved, void** function);

        // As `delegate_type`: the method is [UnmanagedCallersOnly], so it has
        // none.
        wchar_t const* const kUnmanagedCallersOnly = bit_cast<wchar_t const*>(~uintptr_t{0});

        string utf8(std::wstring_view text)
        {
            int const length = static_cast<int>(text.size());
            int const bytes  = WideCharToMultiByte(CP_UTF8, 0, text.data(), length, nullptr, 0, nullptr, nullptr);
            string    result(static_cast<size_t>(std::max(bytes, 0)), '\0');
            WideCharToMultiByte(CP_UTF8, 0, text.data(), length, result.data(), bytes, nullptr, nullptr);
            return result;
        }

        string utf8(fs::path const& path)
        {
            return encke::utf8(path);
        }

        // hostfxr explaining what it wanted and what it found.
        void write_error(wchar_t const* message)
        {
            log::error("dotnet: %s", utf8(std::wstring_view{message}).c_str());
        }

        // -- finding it --

        optional<fs::path> environment_path(wchar_t const* name)
        {
            DWORD const needed = GetEnvironmentVariableW(name, nullptr, 0);
            if (needed == 0)
            {
                return nullopt;
            }
            std::wstring value(needed, L'\0');
            DWORD const  written = GetEnvironmentVariableW(name, value.data(), needed);
            if (written == 0 || written >= needed)
            {
                return nullopt;
            }
            value.resize(written);
            return fs::path{value};
        }

        // What .NET's installer writes, in the registry's 32-bit view even on
        // x64.
        optional<fs::path> registered_path()
        {
            constexpr DWORD kSubkey32 = 0x0002'0000;   // RRF_SUBKEY_WOW6432KEY, which MinGW may lack

            array<wchar_t, 1024> buffer{};
            DWORD                size   = sizeof(buffer);
            LSTATUS const        status = RegGetValueW(
                HKEY_LOCAL_MACHINE, L"SOFTWARE\\dotnet\\Setup\\InstalledVersions\\x64", L"InstallLocation",
                RRF_RT_REG_SZ | kSubkey32, nullptr, buffer.data(), &size);
            return status == ERROR_SUCCESS ? optional<fs::path>{buffer.data()} : nullopt;
        }

        // A package's own runtime first, then in the order nethost looks.
        optional<fs::path> find_dotnet_root()
        {
            vector<optional<fs::path>> candidates{
#if ENCKE_PACKAGED
                executable_directory() / "dotnet",
#endif
                environment_path(L"DOTNET_ROOT_X64"),
                environment_path(L"DOTNET_ROOT"),
                registered_path(),
            };
            if (optional<fs::path> const programs = environment_path(L"ProgramFiles"))
            {
                candidates.emplace_back(*programs / "dotnet");
            }

            for (optional<fs::path> const& candidate : candidates)
            {
                std::error_code error;
                if (candidate.has_value() && fs::is_directory(*candidate / "host" / "fxr", error))
                {
                    return candidate;
                }
            }
            return nullopt;
        }

        struct Version
        {
            array<u32, 3> numbers{};

            // 10.0.0-rc.2 comes before 10.0.0.
            bool   release = true;
            string tag;

            auto operator<=>(Version const&) const = default;
        };

        // major.minor.patch, and maybe a tag; any other folder is no version.
        optional<Version> parse_version(string_view text)
        {
            Version version;
            if (size_t const dash = text.find('-'); dash != string_view::npos)
            {
                version.release = false;
                version.tag     = text.substr(dash + 1);
                text            = text.substr(0, dash);
            }

            char const*       at  = text.data();
            char const* const end = text.data() + text.size();
            for (size_t i = 0; i < version.numbers.size(); ++i)
            {
                if (i > 0 && (at == end || *at++ != '.'))
                {
                    return nullopt;
                }
                auto const [next, error] = std::from_chars(at, end, version.numbers[i]);
                if (error != std::errc{})
                {
                    return nullopt;
                }
                at = next;
            }
            return at == end ? optional<Version>{version} : nullopt;
        }

        // The newest: it can start every runtime installed, older ones
        // included.
        optional<fs::path> find_hostfxr(fs::path const& root)
        {
            optional<Version>  best;
            optional<fs::path> result;
            std::error_code    error;
            for (fs::directory_entry const& entry : fs::directory_iterator(root / "host" / "fxr", error))
            {
                optional<Version> const version = parse_version(utf8(entry.path().filename()));
                fs::path const          dll     = entry.path() / "hostfxr.dll";
                std::error_code         missing;
                if (version.has_value() && fs::is_regular_file(dll, missing) && (!best.has_value() || *best < *version))
                {
                    best   = version;
                    result = dll;
                }
            }
            return result;
        }

        // -- starting it --

        // hostfxr and the runtime report failure as a negative HRESULT.
        bool succeeded(i32 status, char const* what)
        {
            if (status < 0)
            {
                log::error("dotnet: %s failed: 0x%08x", what, static_cast<u32>(status));
            }
            return status >= 0;
        }

        // The runtime's get_function_pointer, or null having logged why not.
        void* start_runtime(fs::path const& assembly)
        {
            optional<fs::path> const root    = find_dotnet_root();
            optional<fs::path> const hostfxr = root.has_value() ? find_hostfxr(*root) : nullopt;
            if (!hostfxr.has_value())
            {
                log::error("dotnet: .NET 10 is not installed; get it from https://dotnet.microsoft.com/download");
                return nullptr;
            }

            // Never freed: the runtime cannot be unloaded.
            HMODULE const module = LoadLibraryW(hostfxr->c_str());
            if (module == nullptr)
            {
                log::error("dotnet: cannot load %s: error %lu", utf8(*hostfxr).c_str(), GetLastError());
                return nullptr;
            }
            auto const initialize   = bit_cast<InitializeFn>(GetProcAddress(module, "hostfxr_initialize_for_runtime_config"));
            auto const get_delegate = bit_cast<GetDelegateFn>(GetProcAddress(module, "hostfxr_get_runtime_delegate"));
            auto const close        = bit_cast<CloseFn>(GetProcAddress(module, "hostfxr_close"));
            auto const set_writer   = bit_cast<SetErrorWriterFn>(GetProcAddress(module, "hostfxr_set_error_writer"));
            if (initialize == nullptr || get_delegate == nullptr || close == nullptr || set_writer == nullptr)
            {
                log::error("dotnet: %s is too old", utf8(*hostfxr).c_str());
                return nullptr;
            }
            set_writer(write_error);

            fs::path const             config = fs::path{assembly}.replace_extension(".runtimeconfig.json");
            InitializeParameters const parameters{
                .size        = sizeof(InitializeParameters),
                .host_path   = nullptr,
                .dotnet_root = root->c_str(),
            };
            Context   context     = nullptr;
            bool const initialized = succeeded(initialize(config.c_str(), &parameters, &context), "starting .NET");

            // The runtime starts at the first of these. What they return
            // outlives the context.
            void* load_assembly        = nullptr;
            void* get_function_pointer = nullptr;
            bool const ready =
                initialized &&
                succeeded(get_delegate(context, Delegate::LoadAssembly, &load_assembly), "starting the runtime") &&
                succeeded(get_delegate(context, Delegate::GetFunctionPointer, &get_function_pointer), "starting the runtime");
            if (context != nullptr)
            {
                close(context);
            }
            if (!ready ||
                !succeeded(bit_cast<LoadAssemblyFn>(load_assembly)(assembly.c_str(), nullptr, nullptr),
                           utf8(assembly).c_str()))
            {
                return nullptr;
            }
            return get_function_pointer;
        }
    }

    DotNet const* DotNet::start(std::filesystem::path const& assembly)
    {
        static DotNet const running = [&] {
            DotNet dotnet;
            dotnet.get_function_pointer_ = start_runtime(assembly);
            return dotnet;
        }();
        return running.get_function_pointer_ != nullptr ? &running : nullptr;
    }

    void* DotNet::find(wchar_t const* type, wchar_t const* method) const
    {
        void*     function = nullptr;
        i32 const status   = bit_cast<GetFunctionPointerFn>(get_function_pointer_)(
            type, method, kUnmanagedCallersOnly, nullptr, nullptr, &function);
        return succeeded(status, utf8(std::wstring_view{type}).c_str()) ? function : nullptr;
    }
}
