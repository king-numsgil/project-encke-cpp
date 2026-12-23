namespace Encke.ModHost;

/// <summary>A mod found on disk, none of its code loaded.</summary>
/// <param name="Directory">Its folder.</param>
/// <param name="Manifest">Its mod.json.</param>
/// <param name="Assembly">What its DLL says, or null if it has none.</param>
internal sealed record FoundMod(string Directory, ModManifest Manifest, AssemblyFacts? Assembly)
{
    public string Id => Manifest.Id;
}

/// <summary>
/// Which mods there are and in which order to load them. Nothing of theirs has
/// run yet, so every mistake can be found and told at once.
/// </summary>
internal static class ModCatalog
{
    private const string ApiAssembly = "Encke.Api";
    private const string HostAssembly = "ModHost";

    /// <summary>Reads every folder in <paramref name="modsPath"/>, in the order of their names.</summary>
    /// <param name="modsPath">The folder of mods.</param>
    /// <param name="broken">Gets the folders that could not be read, each also in <paramref name="problems"/>.</param>
    /// <param name="problems">Gets every mistake found.</param>
    public static List<FoundMod> Scan(string modsPath, HashSet<string> broken, List<string> problems)
    {
        var found = new List<FoundMod>();
        if (!System.IO.Directory.Exists(modsPath))
        {
            problems.Add($"there is no mods folder at {modsPath}");
            return found;
        }
        foreach (string directory in System.IO.Directory.EnumerateDirectories(modsPath).Order(StringComparer.Ordinal))
        {
            if (Read(directory, problems) is { } mod)
            {
                found.Add(mod);
            }
            else
            {
                broken.Add(Path.GetFileName(directory));
            }
        }
        return found;
    }

    /// <summary>
    /// Checks the mods against each other and the API, and orders them: each
    /// after what it depends on, and otherwise by id, so the order is the same
    /// on every machine.
    /// </summary>
    /// <param name="mods">The mods, in any order.</param>
    /// <param name="api">The version of Encke.Api there is.</param>
    /// <param name="broken">Mods that are there but could not be read, so that nobody is told they are missing.</param>
    /// <param name="problems">Gets every mistake found. The order means nothing if there is any.</param>
    public static List<FoundMod> Order(IReadOnlyList<FoundMod> mods, SemVersion api, IReadOnlySet<string> broken, List<string> problems)
    {
        var byId = new SortedDictionary<string, FoundMod>(StringComparer.Ordinal);
        foreach (FoundMod mod in mods)
        {
            byId.Add(mod.Id, mod);
        }

        foreach (FoundMod mod in byId.Values)
        {
            CheckVersions(mod, byId, api, broken, problems);
        }
        CheckAssemblies(byId, problems);

        var order = new List<FoundMod>();
        var placed = new HashSet<string>();
        var path = new List<string>();
        foreach (FoundMod mod in byId.Values)
        {
            Place(mod, byId, placed, path, order, problems);
        }
        return order;
    }

    private static FoundMod? Read(string directory, List<string> problems)
    {
        string folder = Path.GetFileName(directory);
        string json;
        try
        {
            json = File.ReadAllText(Path.Combine(directory, ModManifest.FileName));
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException)
        {
            problems.Add($"{folder}: cannot read {ModManifest.FileName}: {e.Message}");
            return null;
        }

        if (ModManifest.Parse(json, folder, problems) is not { } manifest)
        {
            return null;
        }
        if (manifest.Assembly is null)
        {
            return new FoundMod(directory, manifest, null);
        }
        try
        {
            return new FoundMod(directory, manifest, AssemblyFacts.Read(Path.Combine(directory, manifest.Assembly)));
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or BadImageFormatException)
        {
            problems.Add($"{folder}: cannot read {manifest.Assembly}: {e.Message}");
            return null;
        }
    }

    private static void CheckVersions(FoundMod mod, SortedDictionary<string, FoundMod> byId, SemVersion api, IReadOnlySet<string> broken, List<string> problems)
    {
        if (!api.Satisfies(mod.Manifest.Encke))
        {
            problems.Add($"{mod.Id} wants Encke {mod.Manifest.Encke}, and this is {api}");
        }
        foreach ((string id, SemVersion wanted) in mod.Manifest.Dependencies)
        {
            if (byId.TryGetValue(id, out FoundMod? dependency))
            {
                if (!dependency.Manifest.Version.Satisfies(wanted))
                {
                    problems.Add($"{mod.Id} wants {id} {wanted}, and {dependency.Manifest.Version} is installed");
                }
            }
            else if (!broken.Contains(id))
            {
                problems.Add($"{mod.Id} wants {id} {wanted}, which is not installed");
            }
        }
    }

    // That each mod.json agrees with its DLL: what it was compiled against is
    // what will be missing at run time, whatever the file says.
    private static void CheckAssemblies(SortedDictionary<string, FoundMod> byId, List<string> problems)
    {
        var owners = new Dictionary<string, FoundMod>();
        foreach (FoundMod mod in byId.Values)
        {
            if (mod.Assembly is not { } assembly)
            {
                continue;
            }
            if (assembly.Name is ApiAssembly or HostAssembly)
            {
                problems.Add($"{mod.Id}: its assembly cannot be named {assembly.Name}, which is the engine's");
            }
            else if (!owners.TryAdd(assembly.Name, mod))
            {
                problems.Add($"{mod.Id} and {owners[assembly.Name].Id} both have an assembly named {assembly.Name}");
            }
            if (assembly.Version != mod.Manifest.Version)
            {
                problems.Add($"{mod.Id}: {mod.Manifest.Assembly} is version {assembly.Version}, and its mod.json says {mod.Manifest.Version}");
            }
        }

        foreach (FoundMod mod in byId.Values)
        {
            foreach ((string name, SemVersion compiled) in mod.Assembly?.References ?? new Dictionary<string, SemVersion>())
            {
                if (name == ApiAssembly)
                {
                    Agree(mod, "encke", mod.Manifest.Encke, compiled, problems);
                }
                else if (name == HostAssembly)
                {
                    problems.Add($"{mod.Id} uses {HostAssembly}, which is not for mods");
                }
                else if (owners.TryGetValue(name, out FoundMod? owner) && owner != mod)
                {
                    if (mod.Manifest.Dependencies.TryGetValue(owner.Id, out SemVersion declared))
                    {
                        Agree(mod, owner.Id, declared, compiled, problems);
                    }
                    else
                    {
                        problems.Add($"{mod.Id} uses {name}, so its mod.json must have {owner.Id} in \"dependencies\"");
                    }
                }
            }
        }
    }

    private static void Agree(FoundMod mod, string what, SemVersion declared, SemVersion compiled, List<string> problems)
    {
        if (!declared.Satisfies(compiled))
        {
            problems.Add($"{mod.Id} was compiled against {what} {compiled}, and its mod.json says {declared}");
        }
    }

    // Depth first. `path` is the chain of mods being placed, so meeting one of
    // them again is a cycle, and the chain from it on is what to show.
    private static void Place(FoundMod mod, SortedDictionary<string, FoundMod> byId, HashSet<string> placed, List<string> path, List<FoundMod> order, List<string> problems)
    {
        if (placed.Contains(mod.Id))
        {
            return;
        }
        int start = path.IndexOf(mod.Id);
        if (start >= 0)
        {
            problems.Add($"these mods depend on each other in a circle: {string.Join(" -> ", path.Skip(start).Append(mod.Id))}");
            return;
        }
        path.Add(mod.Id);
        foreach (string id in mod.Manifest.Dependencies.Keys)
        {
            if (byId.TryGetValue(id, out FoundMod? dependency))
            {
                Place(dependency, byId, placed, path, order, problems);
            }
        }
        path.RemoveAt(path.Count - 1);
        placed.Add(mod.Id);
        order.Add(mod);
    }
}
