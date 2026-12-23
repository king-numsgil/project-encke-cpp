using System.Text.Json;
using System.Text.Json.Nodes;
using System.Text.Json.Serialization;

namespace Encke;

/// <summary>
/// The mods' own files, by name: <c>base:ships/torchship.json</c>, or
/// <c>ships/torchship.json</c> to the mod whose it is. JSON is read as other
/// mods' patches leave it.
/// </summary>
internal sealed class ContentFiles
{
    private sealed record Patched(JsonNode Json, string By);

    private static readonly JsonSerializerOptions s_json = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.SnakeCaseLower,
        UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow,
        AllowDuplicateProperties = false,
        RespectRequiredConstructorParameters = true,
        RespectNullableAnnotations = true,
        ReadCommentHandling = JsonCommentHandling.Skip,
        Converters = { new JsonStringEnumConverter(JsonNamingPolicy.SnakeCaseLower, allowIntegerValues: false) },
    };

    private static readonly JsonDocumentOptions s_document = new()
    {
        AllowDuplicateProperties = false,
        CommentHandling = JsonCommentHandling.Skip,
    };

    private readonly Dictionary<string, string> _folders = [];
    private readonly Dictionary<string, Patched> _patched = [];

    /// <summary>Adds a mod and the folder its files are in.</summary>
    public void Add(string mod, string folder) => _folders.Add(mod, folder);

    /// <summary>Splits a name, as <paramref name="mod"/> writes it, into whose file it is and its path there.</summary>
    /// <exception cref="InvalidDataException">It is not a name, or there is no such mod.</exception>
    public (string Mod, string File) Split(string mod, string name)
    {
        int colon = name.IndexOf(':');
        string owner = colon < 0 ? mod : name[..colon];
        string file = name[(colon + 1)..];
        if (file.Contains('\\') || file.Contains(':') || file.Split('/').Any(part => part is "" or "." or ".."))
        {
            throw new InvalidDataException($"{mod}: \"{name}\" is not a file's name; write it as other_mod:folder/file.json, or folder/file.json for your own");
        }
        return _folders.ContainsKey(owner)
            ? (owner, file)
            : throw new InvalidDataException($"{mod}: \"{name}\": there is no mod \"{owner}\"");
    }

    /// <summary>The full path of a file.</summary>
    /// <exception cref="InvalidDataException">There is no such file.</exception>
    public string PathOf(string mod, string name)
    {
        (string owner, string file) = Split(mod, name);
        string path = Path.GetFullPath(Path.Combine(_folders[owner], file));
        return File.Exists(path) ? path : throw new InvalidDataException($"{owner}: {file}: there is no such file");
    }

    /// <summary>Reads a JSON file into a type.</summary>
    /// <exception cref="InvalidDataException">It cannot be read, or does not fit.</exception>
    public T Read<T>(string mod, string name) where T : class
    {
        (string owner, string file) = Split(mod, name);
        _patched.TryGetValue($"{owner}:{file}", out Patched? patched);
        try
        {
            T? read = patched is null
                ? JsonSerializer.Deserialize<T>(File.ReadAllText(Path.Combine(_folders[owner], file)), s_json)
                : patched.Json.Deserialize<T>(s_json);
            return read ?? throw new JsonException("it is null");
        }
        catch (Exception e) when (e is JsonException or IOException or UnauthorizedAccessException)
        {
            throw new InvalidDataException($"{owner}: {file}{(patched is null ? "" : $", as patched by {patched.By}")}: {e.Message}", e);
        }
    }

    /// <summary>Reads any JSON of a mod's own, as it is on disk.</summary>
    /// <exception cref="InvalidDataException">It cannot be read.</exception>
    public JsonNode ReadNode(string mod, string name)
    {
        (string owner, string file) = Split(mod, name);
        try
        {
            return JsonNode.Parse(File.ReadAllText(Path.Combine(_folders[owner], file)), documentOptions: s_document)
                ?? throw new JsonException("it is null");
        }
        catch (Exception e) when (e is JsonException or IOException or UnauthorizedAccessException)
        {
            throw new InvalidDataException($"{owner}: {file}: {e.Message}", e);
        }
    }

    /// <summary>Changes what a file reads as from now on, on top of the patches before.</summary>
    /// <param name="by">The mod that does.</param>
    /// <param name="target">The file, by its full name.</param>
    /// <param name="change">Makes the change, to a document of its own: if it throws, nothing has changed.</param>
    public void Patch(string by, string target, Action<JsonNode> change)
    {
        (string owner, string file) = Split(by, target);
        string name = $"{owner}:{file}";
        _patched.TryGetValue(name, out Patched? before);
        JsonNode json = before?.Json.DeepClone() ?? ReadNode(owner, file);
        change(json);
        _patched[name] = new Patched(json, before is null ? by : before.By.Split(", ").Contains(by) ? before.By : $"{before.By}, {by}");
    }
}
