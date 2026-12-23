namespace Encke;

/// <summary>What the game knows of a mod, handed to it in <see cref="IMod.OnLoad"/>.</summary>
public sealed class ModContext
{
    internal ModContext(string id, string name, Version version, string directory)
    {
        Id = id;
        Name = name;
        Version = version;
        Directory = directory;
        Log = new ModLog(id);
    }

    /// <summary>The mod's id, from its mod.json: lower case, unique among the mods loaded.</summary>
    public string Id { get; }

    /// <summary>The mod's name as people read it, from its mod.json.</summary>
    public string Name { get; }

    /// <summary>The mod's version, from its mod.json: major, minor and patch (<see cref="Version.Build"/>).</summary>
    public Version Version { get; }

    /// <summary>The absolute path of the mod's folder, where its DLL and its own files are. Treat it as read-only.</summary>
    public string Directory { get; }

    /// <summary>The game's log, with this mod's id on every line.</summary>
    public ModLog Log { get; }
}
