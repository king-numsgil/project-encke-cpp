using System.Reflection;
using System.Runtime.Loader;

namespace Encke.ModHost;

/// <summary>
/// Where one mod's DLLs are loaded. Each mod has its own, so that two can bring
/// different versions of one package. Never unloaded: reloading is a restart.
/// </summary>
/// <param name="id">The mod's id.</param>
/// <param name="path">Its DLL.</param>
/// <param name="shared">
/// Assemblies it shares with others, by name: Encke.Api and those of the mods
/// it depends on. A type is its assembly as loaded, not its name, so a second
/// copy of one of these would have types of its own that fit nobody else's.
/// </param>
internal sealed class ModLoadContext(string id, string path, IReadOnlyDictionary<string, Assembly> shared)
    : AssemblyLoadContext($"mod:{id}")
{
    // Reads the mod's .deps.json, for its NuGet packages and native libraries.
    private readonly AssemblyDependencyResolver _resolver = new(path);

    public Assembly LoadMain() => LoadFromAssemblyPath(path);

    protected override Assembly? Load(AssemblyName name)
    {
        // First, so that a copy the mod ships by mistake is never used.
        if (shared.TryGetValue(name.Name!, out Assembly? assembly))
        {
            return assembly;
        }
        // Null falls back to the default context, which has .NET itself.
        return _resolver.ResolveAssemblyToPath(name) is { } own ? LoadFromAssemblyPath(own) : null;
    }

    protected override nint LoadUnmanagedDll(string name) =>
        _resolver.ResolveUnmanagedDllToPath(name) is { } own ? LoadUnmanagedDllFromPath(own) : 0;
}
