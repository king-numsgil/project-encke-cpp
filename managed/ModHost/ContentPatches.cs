using System.Text.Json.Nodes;
using Encke.Wire;

namespace Encke.ModHost;

/// <summary>
/// The changes mods make to each other's JSON: every file in a mod's
/// <c>patches</c> folder. docs/modding/patches.md is the guide.
/// </summary>
internal static class ContentPatches
{
    public const string Folder = "patches";

    /// <summary>
    /// The mods' files with every patch applied, in load order and by file name
    /// within a mod, so that the result is the same on every machine.
    /// </summary>
    /// <param name="mods">The mods, in load order.</param>
    /// <param name="problems">Gets every mistake found.</param>
    public static ContentFiles Apply(IReadOnlyList<FoundMod> mods, List<string> problems)
    {
        var files = new ContentFiles();
        foreach (FoundMod mod in mods)
        {
            files.Add(mod.Id, mod.Directory);
        }

        // What each place was last set by, to tell of two mods at odds.
        var setBy = new Dictionary<string, string>();
        foreach (FoundMod mod in mods)
        {
            string folder = Path.Combine(mod.Directory, Folder);
            if (!Directory.Exists(folder))
            {
                continue;
            }
            IEnumerable<string> patches = Directory.EnumerateFiles(folder, "*.json", SearchOption.AllDirectories)
                .Select(path => Path.GetRelativePath(mod.Directory, path).Replace('\\', '/'))
                .Order(StringComparer.Ordinal);
            foreach (string patch in patches)
            {
                try
                {
                    Apply(mod, patch, files, setBy);
                }
                catch (InvalidDataException e)
                {
                    // One that could not be read names the file itself.
                    string where = $"{mod.Id}: {patch}";
                    problems.Add(e.Message.StartsWith(where, StringComparison.Ordinal) ? e.Message : $"{where}: {e.Message}");
                }
            }
        }
        return files;
    }

    private static void Apply(FoundMod mod, string patch, ContentFiles files, Dictionary<string, string> setBy)
    {
        (string target, List<JsonChange> changes) = Parse(files.ReadNode(mod.Id, patch));
        (string owner, string file) = files.Split(mod.Id, target);
        if (owner == mod.Id)
        {
            throw new InvalidDataException($"{target} is the mod's own; change the file itself");
        }
        if (!mod.Manifest.Dependencies.ContainsKey(owner))
        {
            throw new InvalidDataException($"it changes {target}, so mod.json must have {owner} in \"dependencies\"");
        }

        files.Patch(mod.Id, target, json =>
        {
            for (int i = 0; i < changes.Count; ++i)
            {
                try
                {
                    changes[i].Apply(json);
                }
                catch (InvalidDataException e)
                {
                    throw new InvalidDataException($"change {i + 1}, {changes[i].Operation.ToString().ToLowerInvariant()} {changes[i].Path} in {target}: {e.Message}");
                }
            }
        });

        foreach (JsonChange change in changes)
        {
            string place = $"{owner}:{file}{change.Path}";
            Engine.Log(LogLevel.Info, "mods: ", $"{mod.Id} patches {owner}:{file}: {change.Operation.ToString().ToLowerInvariant()} {change.Path}");
            if (setBy.TryGetValue(place, out string? before) && before != mod.Id)
            {
                Engine.Log(LogLevel.Warn, "mods: ", $"{before} had changed that too; {mod.Id} loads later, so its change stands");
            }
            setBy[place] = mod.Id;
        }
    }

    // By hand: a value that is null and one that is missing are not the same.
    private static (string Target, List<JsonChange> Changes) Parse(JsonNode json)
    {
        JsonObject file = Object(json, "the file", "target", "changes");
        string target = Text(file, "target");
        if (file["changes"] is not JsonArray { Count: > 0 } list)
        {
            throw new InvalidDataException("\"changes\" must be a list of at least one");
        }

        var changes = new List<JsonChange>();
        foreach (JsonNode? item in list)
        {
            string which = $"change {changes.Count + 1}";
            JsonObject change = Object(item, which, "op", "path", "value");
            JsonOperation operation = Text(change, "op") switch
            {
                "add" => JsonOperation.Add,
                "replace" => JsonOperation.Replace,
                "remove" => JsonOperation.Remove,
                string other => throw new InvalidDataException($"{which}: \"op\" is \"{other}\", not add, replace or remove"),
            };
            if (change.ContainsKey("value") == (operation == JsonOperation.Remove))
            {
                throw new InvalidDataException(operation == JsonOperation.Remove
                    ? $"{which}: to remove takes no \"value\""
                    : $"{which}: there is no \"value\"");
            }
            changes.Add(new JsonChange(operation, Text(change, "path"), change["value"]));
        }
        return (target, changes);
    }

    private static JsonObject Object(JsonNode? json, string what, params ReadOnlySpan<string> keys)
    {
        if (json is not JsonObject map)
        {
            throw new InvalidDataException($"{what} is not an object, {{ }}");
        }
        foreach ((string key, _) in map)
        {
            if (!keys.Contains(key))
            {
                throw new InvalidDataException($"{what} has a key \"{key}\", which means nothing there");
            }
        }
        return map;
    }

    private static string Text(JsonObject map, string key) =>
        map[key] is JsonValue value && value.TryGetValue(out string? text)
            ? text
            : throw new InvalidDataException($"\"{key}\" is missing, or not text");
}
