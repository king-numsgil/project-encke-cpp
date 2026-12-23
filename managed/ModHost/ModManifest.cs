using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.RegularExpressions;

namespace Encke.ModHost;

/// <summary>A mod.json, read and checked. docs/modding/mod-json.md describes the file.</summary>
/// <param name="Id">Unique among the mods, and its folder's name.</param>
/// <param name="Name">For people.</param>
/// <param name="Version">The mod's own.</param>
/// <param name="Encke">The oldest Encke.Api it works with.</param>
/// <param name="Assembly">Its DLL's file name, or null for a mod without code.</param>
/// <param name="Dependencies">The oldest version it works with of each mod it needs, by id.</param>
internal sealed partial record ModManifest(
    string Id,
    string Name,
    SemVersion Version,
    SemVersion Encke,
    string? Assembly,
    IReadOnlyDictionary<string, SemVersion> Dependencies)
{
    public const string FileName = "mod.json";

    // As written. Strings, so that a bad version is named and not only refused.
    private sealed record Json(
        string Id,
        string Name,
        string Version,
        string Encke,
        string? Assembly = null,
        Dictionary<string, string>? Dependencies = null);

    private static readonly JsonSerializerOptions s_options = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.SnakeCaseLower,
        UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow,
        AllowDuplicateProperties = false,
        RespectRequiredConstructorParameters = true,
        RespectNullableAnnotations = true,
        ReadCommentHandling = JsonCommentHandling.Skip,
    };

    [GeneratedRegex("^[a-z][a-z0-9_]*$")]
    private static partial Regex IdPattern();

    /// <summary>Reads the file's text.</summary>
    /// <param name="json">The text.</param>
    /// <param name="folder">The name of the folder it is in, which must be the id.</param>
    /// <param name="problems">Gets every mistake found.</param>
    /// <returns>The manifest, or null if there was any mistake.</returns>
    public static ModManifest? Parse(string json, string folder, List<string> problems)
    {
        Json? file;
        try
        {
            file = JsonSerializer.Deserialize<Json>(json, s_options);
        }
        catch (JsonException e)
        {
            problems.Add($"{folder}: {FileName}: {e.Message}");
            return null;
        }
        if (file is null)
        {
            problems.Add($"{folder}: {FileName} is null");
            return null;
        }

        int before = problems.Count;
        void Wrong(string what) => problems.Add($"{folder}: {FileName}: {what}");

        SemVersion Read(string key, string text)
        {
            if (!SemVersion.TryParse(text, out SemVersion version))
            {
                Wrong($"\"{key}\" is \"{text}\", not a version such as 1.0.0");
            }
            return version;
        }

        if (!IdPattern().IsMatch(file.Id))
        {
            Wrong($"\"id\" is \"{file.Id}\"; use lower case letters, digits and _, starting with a letter");
        }
        else if (file.Id == "encke")
        {
            Wrong("the id \"encke\" is the engine's");
        }
        else if (file.Id != folder)
        {
            Wrong($"\"id\" is \"{file.Id}\", but the folder is \"{folder}\"; they must match");
        }
        if (string.IsNullOrWhiteSpace(file.Name))
        {
            Wrong("\"name\" is empty");
        }
        if (file.Assembly is not null
            && (Path.GetFileName(file.Assembly) != file.Assembly || !file.Assembly.EndsWith(".dll", StringComparison.Ordinal)))
        {
            Wrong($"\"assembly\" is \"{file.Assembly}\", not the name of a .dll in the mod's folder");
        }

        SemVersion own = Read("version", file.Version);
        SemVersion encke = Read("encke", file.Encke);
        var dependencies = new SortedDictionary<string, SemVersion>(StringComparer.Ordinal);
        foreach ((string id, string version) in file.Dependencies ?? [])
        {
            if (id == file.Id)
            {
                Wrong("the mod depends on itself");
            }
            dependencies[id] = Read($"dependencies.{id}", version);
        }

        return problems.Count > before ? null : new ModManifest(file.Id, file.Name, own, encke, file.Assembly, dependencies);
    }
}
