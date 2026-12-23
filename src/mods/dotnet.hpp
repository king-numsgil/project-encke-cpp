#pragma once

#include <filesystem>

namespace encke::mods
{
    // .NET, running in this process. It starts once and cannot be stopped or
    // started again, so there is one of these, for good; see docs/mods.md.
    //
    // hostfxr.dll is found and loaded by hand, which is all that .NET's own
    // nethost library does, so nothing of .NET's is linked.
    class DotNet
    {
    public:
        // Starts the newest .NET 10 installed, as `assembly`'s
        // .runtimeconfig.json asks, and loads `assembly` into it. The first
        // call does it; later ones return the same. Null if it failed, having
        // logged why.
        static DotNet const* start(std::filesystem::path const& assembly);

        // A static method marked [UnmanagedCallersOnly], public or not, to be
        // cast to its type. `type` is qualified by its assembly:
        // L"Namespace.Type, Assembly". Null if there is none, having logged
        // it.
        void* find(wchar_t const* type, wchar_t const* method) const;

    private:
        void* get_function_pointer_ = nullptr;
    };
}
