using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Encke.ModHost;

/// <summary>One file of a universe, for a menu.</summary>
/// <param name="Folder">The universe's folder.</param>
/// <param name="Older">0 for the universe as it was left, and 1 and up for the saves before that.</param>
/// <param name="Name">What the player called it, or its folder if the file does not say.</param>
/// <param name="When">When it was saved, UTC.</param>
/// <param name="Problem">Why it cannot be loaded, or null.</param>
/// <param name="Note">What to know before loading it, or null.</param>
internal sealed record SaveSummary(string Folder, int Older, string Name, DateTime When, string? Problem, string? Note);

/// <summary>
/// The universes on disk: a folder for each, with the universe as it was left in
/// <c>universe.json</c> and the saves before that in <c>universe.1.json</c> and up.
/// </summary>
/// <param name="directory">The folder with those folders. It need not be there.</param>
internal sealed class SaveFiles(string directory)
{
    /// <summary>How many saves before the last are kept.</summary>
    public const int Backups = 3;

    // There only while a universe is being saved: the new save, and the one it replaced.
    private const string NextFile = "universe.new.json";
    private const string LastFile = "universe.old.json";

    // Windows takes these for devices, whatever comes after a dot.
    private static readonly string[] s_devices =
        ["CON", "PRN", "AUX", "NUL", .. Enumerable.Range(1, 9).SelectMany(n => (string[])[$"COM{n}", $"LPT{n}"])];

    private static readonly char[] s_forbidden = ['<', '>', ':', '"', '/', '\\', '|', '?', '*'];

    /// <summary>Every universe, the last saved first, each followed by its older saves.</summary>
    /// <param name="mods">Those that are loaded, to say which saves can be.</param>
    /// <exception cref="IOException">The folder cannot be read.</exception>
    /// <exception cref="UnauthorizedAccessException">Nor may it be.</exception>
    public List<SaveSummary> List(IReadOnlyList<FoundMod> mods)
    {
        if (!Directory.Exists(directory))
        {
            return [];
        }
        var universes = new List<List<SaveSummary>>();
        foreach (string path in Directory.EnumerateDirectories(directory).Order(StringComparer.Ordinal))
        {
            string folder = Path.GetFileName(path);
            List<SaveSummary> saves = [.. Enumerable.Range(0, Backups + 1).Where(older => File.Exists(PathOf(folder, older))).Select(older => Describe(folder, older, mods))];
            if (saves.Count > 0)
            {
                universes.Add(saves);
            }
        }
        return [.. universes.OrderByDescending(saves => saves[0].When).SelectMany(saves => saves)];
    }

    private SaveSummary Describe(string folder, int older, IReadOnlyList<FoundMod> mods)
    {
        try
        {
            SaveDocument save = Parse(folder, older);
            return new SaveSummary(folder, older, save.Name, save.SavedAt, ProblemOf(save, mods), NoteOf(save, mods));
        }
        catch (InvalidDataException e)
        {
            return new SaveSummary(folder, older, folder, File.GetLastWriteTimeUtc(PathOf(folder, older)), e.Message, null);
        }
    }

    /// <summary>A folder for a new universe, which no other has. Makes nothing.</summary>
    /// <param name="name">What the player calls it.</param>
    /// <returns>The folder, or null if there is nothing in the name.</returns>
    public string? NewFolder(string name)
    {
        string folder = new([.. name.Select(c => c < ' ' || s_forbidden.Contains(c) ? '_' : c)]);
        // Cut short, though not through the middle of a letter outside the first 65536.
        folder = folder.Length <= 60 ? folder : folder[..(char.IsHighSurrogate(folder[59]) ? 59 : 60)];
        folder = folder.Trim().TrimEnd('.', ' ');
        if (folder.Length == 0)
        {
            return null;
        }
        if (s_devices.Contains(folder.Split('.')[0].TrimEnd(), StringComparer.OrdinalIgnoreCase))
        {
            folder = $"_{folder}";
        }
        string free = folder;
        for (int number = 2; Path.Exists(Path.Combine(directory, free)); ++number)
        {
            free = $"{folder} {number}";
        }
        return free;
    }

    /// <summary>Saves a universe. If it fails at any point, the one before is still there.</summary>
    /// <exception cref="IOException">It could not be written.</exception>
    /// <exception cref="UnauthorizedAccessException">Nor may it be.</exception>
    public void Write(string folder, SaveDocument save)
    {
        string current = PathOf(folder, 0);
        string next = Path.Combine(directory, folder, NextFile);
        string last = Path.Combine(directory, folder, LastFile);
        Directory.CreateDirectory(Path.Combine(directory, folder));

        // Whole and on the disk before anything takes its place.
        using (FileStream file = File.Create(next))
        {
            JsonSerializer.Serialize(file, save, SaveJson.Options);
            file.Flush(flushToDisk: true);
        }
        if (!File.Exists(current))
        {
            File.Move(next, current);
            return;
        }

        // The older ones move along only once the new one is in place, or saves that
        // fail again and again would push them all out.
        File.Replace(next, current, last, ignoreMetadataErrors: true);
        for (int older = Backups; older > 1; --older)
        {
            if (File.Exists(PathOf(folder, older - 1)))
            {
                File.Move(PathOf(folder, older - 1), PathOf(folder, older), overwrite: true);
            }
        }
        File.Move(last, PathOf(folder, 1), overwrite: true);
    }

    /// <summary>Reads a save that can be loaded.</summary>
    /// <param name="folder">Which universe.</param>
    /// <param name="older">Which of its saves.</param>
    /// <param name="mods">Those that are loaded.</param>
    /// <exception cref="InvalidDataException">It cannot be: the message says why.</exception>
    public SaveDocument Read(string folder, int older, IReadOnlyList<FoundMod> mods)
    {
        SaveDocument save = Parse(folder, older);
        return ProblemOf(save, mods) is { } problem ? throw new InvalidDataException(problem) : save;
    }

    /// <summary>Deletes a universe, and its folder unless something else is in there.</summary>
    /// <exception cref="IOException">It could not.</exception>
    /// <exception cref="UnauthorizedAccessException">Nor may it.</exception>
    public void Delete(string folder)
    {
        // The last one first: if this stops half way, what is left is a universe still.
        for (int older = Backups; older >= 0; --older)
        {
            File.Delete(PathOf(folder, older));
        }
        string path = Path.Combine(directory, folder);
        File.Delete(Path.Combine(path, NextFile));
        File.Delete(Path.Combine(path, LastFile));
        if (!Directory.EnumerateFileSystemEntries(path).Any())
        {
            Directory.Delete(path);
        }
    }

    private string PathOf(string folder, int older)
    {
        // A name in this folder, and no way out of it.
        if (folder is "" or "." or ".." || folder.IndexOfAny(s_forbidden) >= 0)
        {
            throw new IOException($"\"{folder}\" is not a universe's folder");
        }
        return Path.Combine(directory, folder, older == 0 ? "universe.json" : $"universe.{older}.json");
    }

    // Reads a file, whatever mods it wants.
    private SaveDocument Parse(string folder, int older)
    {
        try
        {
            // The format first, since another may have none of the rest.
            if (JsonNode.Parse(File.ReadAllText(PathOf(folder, older), Encoding.UTF8)) is not JsonObject save
                || save["format"] is not JsonValue format || !format.TryGetValue(out int number) || number < 1)
            {
                throw new InvalidDataException("This is not a save.");
            }
            if (number > SaveJson.Format)
            {
                throw new InvalidDataException("It was saved by a newer Encke that writes saves differently.");
            }
            SaveJson.Upgrade(save, number, SaveJson.Upgrades);
            return save.Deserialize<SaveDocument>(SaveJson.Options) ?? throw new InvalidDataException("This is not a save.");
        }
        // An ArgumentException is a key that is there twice.
        catch (Exception e) when (e is JsonException or ArgumentException or InvalidOperationException or IOException or UnauthorizedAccessException)
        {
            throw new InvalidDataException($"The file cannot be read: {e.Message}", e);
        }
    }

    private static string? ProblemOf(SaveDocument save, IReadOnlyList<FoundMod> mods)
    {
        string[] missing = [.. save.Mods.Where(m => !mods.Any(found => found.Id == m.Key)).Select(m => $"{m.Key} {m.Value}")];
        return missing.Length == 0 ? null : $"It needs {(missing.Length == 1 ? "a mod that is" : "mods that are")} not installed: {string.Join(", ", missing)}.";
    }

    private static string? NoteOf(SaveDocument save, IReadOnlyList<FoundMod> mods)
    {
        string[] changed =
        [
            .. mods.Where(m => save.Mods.TryGetValue(m.Id, out string? version) && version != m.Manifest.Version.ToString())
                .Select(m => $"{m.Id} was {save.Mods[m.Id]} and is {m.Manifest.Version}"),
        ];
        return changed.Length == 0 ? null : $"Mods have changed since: {string.Join(", ", changed)}.";
    }
}
