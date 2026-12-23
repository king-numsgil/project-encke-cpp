using System.Reflection;
using Encke.Wire;

namespace Encke.ModHost;

/// <summary>A mod's client class, not created until there is something to draw on.</summary>
internal sealed record ClientHalf(ModContext Mod, Type Type);

/// <summary>The mods that are running.</summary>
internal sealed class LoadedMods
{
    private sealed record Running(string Id, IMod Mod);

    // Both in load order; a mod with neither class is a library.
    private readonly List<Running> _running = [];
    private readonly List<ClientHalf> _clientHalves = [];

    private LoadedMods(IReadOnlyList<FoundMod> found) => Found = found;

    /// <summary>Every mod, in load order.</summary>
    public IReadOnlyList<FoundMod> Found { get; }

    public IReadOnlyList<ClientHalf> ClientHalves => _clientHalves;

    /// <summary>A mod by id and version, for a report.</summary>
    public string Describe(string id) => Found.FirstOrDefault(m => m.Id == id) is { } mod ? $"{id} {mod.Manifest.Version}" : id;

    /// <summary>
    /// Finds, checks and loads every mod in <paramref name="modsPath"/>. Any
    /// mistake is logged, every one that can be found before running mods'
    /// code at once, and then none is left running: the game itself is a mod,
    /// so there is no carrying on without.
    /// </summary>
    /// <returns>The mods, or null if anything was wrong.</returns>
    public static LoadedMods? Load(string modsPath)
    {
        var problems = new List<string>();
        var broken = new HashSet<string>();
        SemVersion api = SemVersion.From(typeof(IMod).Assembly.GetName().Version!);

        List<FoundMod> found = ModCatalog.Scan(modsPath, broken, problems);
        List<FoundMod> order = ModCatalog.Order(found, api, broken, problems);
        if (problems.Count == 0 && order.Count == 0)
        {
            problems.Add($"there are no mods in {modsPath}, and the game is one");
        }
        if (problems.Count > 0)
        {
            foreach (string problem in problems)
            {
                Engine.Log(LogLevel.Error, "mods: ", problem);
            }
            return null;
        }

        var mods = new LoadedMods(order);
        var assemblies = new Dictionary<string, Assembly>();
        foreach (FoundMod mod in order)
        {
            try
            {
                mods.Start(mod, assemblies);
            }
            catch (Exception e)
            {
                Engine.Log(LogLevel.Error, "mods: ", $"{mod.Id} failed to load: {FaultReport.Unwrap(e).Message}");
                Engine.Fault(new FaultReport("loading it", mods.Describe(mod.Id), e).Mods(order).ToString());
                mods.Shutdown();
                return null;
            }
        }
        Engine.Log(LogLevel.Info, "mods: ", $"loaded {string.Join(", ", order.Select(m => $"{m.Id} {m.Manifest.Version}"))}");
        return mods;
    }

    /// <summary>Tells the mods the game is ending, last loaded first. A mod that throws does not stop the rest.</summary>
    /// <returns>Whether none threw.</returns>
    public bool Shutdown()
    {
        bool clean = true;
        for (int i = _running.Count - 1; i >= 0; --i)
        {
            try
            {
                _running[i].Mod.OnShutdown();
            }
            catch (Exception e)
            {
                Engine.Log(LogLevel.Error, "mods: ", $"{_running[i].Id} threw as the game ended: {e}");
                clean = false;
            }
        }
        _running.Clear();
        return clean;
    }

    // `assemblies` has those of the mods already loaded, by mod id.
    private void Start(FoundMod mod, Dictionary<string, Assembly> assemblies)
    {
        if (mod.Assembly is null)
        {
            return;
        }

        Assembly api = typeof(IMod).Assembly;
        var shared = new Dictionary<string, Assembly> { [api.GetName().Name!] = api };
        foreach (string id in mod.Manifest.Dependencies.Keys)
        {
            if (assemblies.TryGetValue(id, out Assembly? dependency))
            {
                shared[dependency.GetName().Name!] = dependency;
            }
        }

        var loadContext = new ModLoadContext(mod.Id, Path.Combine(mod.Directory, mod.Manifest.Assembly!), shared);
        Assembly assembly = loadContext.LoadMain();
        assemblies[mod.Id] = assembly;

        Type? modType = OnlyImplementation(assembly, typeof(IMod));
        Type? clientType = OnlyImplementation(assembly, typeof(IClientMod));
        if (modType is not null && modType == clientType)
        {
            throw new InvalidOperationException($"{modType.FullName} is both IMod and IClientMod; a server creates only the first, so they must be two classes");
        }

        var context = new ModContext(mod.Id, mod.Manifest.Name, mod.Manifest.Version.ToVersion(), mod.Directory);
        if (clientType is not null)
        {
            _clientHalves.Add(new ClientHalf(context, clientType));
        }
        if (modType is not null)
        {
            var instance = (IMod)Activator.CreateInstance(modType)!;
            instance.OnLoad(context);
            // Only now: one whose OnLoad threw is not told to shut down.
            _running.Add(new Running(mod.Id, instance));
        }
    }

    private static Type? OnlyImplementation(Assembly assembly, Type contract)
    {
        List<Type> types = [.. assembly.GetExportedTypes().Where(t => t is { IsClass: true, IsAbstract: false } && t.IsAssignableTo(contract))];
        return types.Count <= 1
            ? types.FirstOrDefault()
            : throw new InvalidOperationException($"it has {types.Count} public classes implementing {contract.Name} ({string.Join(", ", types.Select(t => t.FullName))}); one is the most");
    }
}
