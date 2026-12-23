using System.Text.Json;
using System.Text.Json.Serialization;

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

    /// <summary>
    /// Reads one of the mod's own JSON files, such as its tuning values, into a
    /// type of its own. Keys are the type's names in <c>snake_case</c>. Comments
    /// are fine; a key that is missing or unknown is not.
    /// </summary>
    /// <typeparam name="T">A record with a parameter for each key, best.</typeparam>
    /// <param name="file">The file, from the mod's folder, such as <c>config/flight.json</c>.</param>
    /// <exception cref="InvalidDataException">The file cannot be read, or does not fit the type; the message names it and says why.</exception>
    public T ReadJson<T>(string file) where T : class
    {
        ArgumentNullException.ThrowIfNull(file);
        try
        {
            return JsonSerializer.Deserialize<T>(File.ReadAllText(Path.Combine(Directory, file)), s_json)
                ?? throw new JsonException("it is null");
        }
        catch (Exception e) when (e is JsonException or IOException or UnauthorizedAccessException)
        {
            throw new InvalidDataException($"{Id}: {file}: {e.Message}", e);
        }
    }

    private static readonly JsonSerializerOptions s_json = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.SnakeCaseLower,
        UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow,
        AllowDuplicateProperties = false,
        RespectRequiredConstructorParameters = true,
        RespectNullableAnnotations = true,
        ReadCommentHandling = JsonCommentHandling.Skip,
    };
}
