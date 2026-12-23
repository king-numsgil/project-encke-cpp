namespace Encke;

/// <summary>What the game knows of a mod, handed to it in <see cref="IMod.OnLoad"/>.</summary>
public sealed class ModContext
{
    private readonly ContentFiles _files;

    internal ModContext(string id, string name, Version version, string directory, ContentFiles files)
    {
        Id = id;
        Name = name;
        Version = version;
        Directory = directory;
        Log = new ModLog(id);
        _files = files;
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

    /// <summary>
    /// Reads a JSON file, such as the mod's tuning values, into a type of its
    /// own, with every mod's patches to that file applied. Keys are the type's
    /// names in <c>snake_case</c>. Comments are fine; a key that is missing or
    /// unknown is not.
    /// </summary>
    /// <typeparam name="T">A record with a parameter for each key, best.</typeparam>
    /// <param name="file">
    /// The file, from the mod's folder and with forward slashes, such as
    /// <c>config/flight.json</c>. Another mod's goes by that mod's id:
    /// <c>base:ships/torchship.json</c>.
    /// </param>
    /// <exception cref="InvalidDataException">The file cannot be read, or does not fit the type; the message names it and says why.</exception>
    public T ReadJson<T>(string file) where T : class
    {
        ArgumentNullException.ThrowIfNull(file);
        return _files.Read<T>(Id, file);
    }

    /// <summary>The full path of a file, such as a model, for the engine to load.</summary>
    /// <param name="file">As for <see cref="ReadJson"/>: the mod's own, or another's by its id.</param>
    /// <exception cref="InvalidDataException">There is no such file.</exception>
    public string FindFile(string file)
    {
        ArgumentNullException.ThrowIfNull(file);
        return _files.PathOf(Id, file);
    }
}
