using System.Text.Encodings.Web;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Text.Json.Serialization;

namespace Encke;

/// <summary>A saved game, as its file has it. docs/saves.md says what goes in it and why.</summary>
/// <param name="Format">Of the file: <see cref="SaveJson.Format"/> when it was written.</param>
/// <param name="Name">What the player called the universe.</param>
/// <param name="SavedAt">When, UTC.</param>
/// <param name="Scene">Which scene it is in, for what is not a ship.</param>
/// <param name="Step">How many steps it had taken.</param>
/// <param name="Clock">How long its planets had gone round, in seconds. Not the steps': they stand still in most scenarios.</param>
/// <param name="Mods">Every mod it ran with, and its version.</param>
/// <param name="LastShip">The highest number a ship ever had, those that are gone included, so that none gets it again.</param>
/// <param name="Ships">Every ship there was.</param>
/// <param name="State">What each mod wrote that is no ship's, by the mod's id.</param>
internal sealed record SaveDocument(
    int Format, string Name, DateTime SavedAt, string Scene, ulong Step, double Clock, Dictionary<string, string> Mods, uint LastShip,
    List<ShipDocument> Ships, Dictionary<string, JsonObject> State);

/// <summary>A ship in a <see cref="SaveDocument"/>.</summary>
/// <param name="Id">Its number, which it keeps.</param>
/// <param name="Mod">The mod that put it in the world, and puts it back.</param>
/// <param name="Owner">The player's number, or 0.</param>
/// <param name="Flown">Whether it can be flown.</param>
/// <param name="Around">The <see cref="CelestialBody.FullName"/> of what it goes about, or null for the world's frame.</param>
/// <param name="Position">Its origin, in metres from the centre of that.</param>
/// <param name="Rotation">From its frame into the world's.</param>
/// <param name="Velocity">In metres a second about that.</param>
/// <param name="Spin">In radians a second and its own frame.</param>
/// <param name="Knobs">The position of each, by their names.</param>
/// <param name="Gauges">What each reads.</param>
/// <param name="Pages">The page on each display, by their names. Null is blank.</param>
/// <param name="Scrolls">Where the lists are that were scrolled, by the display's name. Only displays that have some.</param>
/// <param name="State">What each mod wrote of it, by the mod's id.</param>
internal sealed record ShipDocument(
    uint Id, string Mod, uint Owner, bool Flown, string? Around, Vec3 Position, Quat Rotation, Vec3 Velocity, Vec3 Spin, Dictionary<string, string> Knobs,
    Dictionary<string, double> Gauges, Dictionary<string, string?> Pages, Dictionary<string, List<ListScroll>> Scrolls, Dictionary<string, JsonObject> State);

/// <summary>How saves are written and read, and how what is in one is made to fit a game that has changed since.</summary>
internal static class SaveJson
{
    /// <summary>
    /// What <see cref="SaveDocument"/> looks like. Raise it with any change there, and add to
    /// <see cref="Upgrades"/>. A higher number than this is not read.
    /// </summary>
    public const int Format = 4;

    /// <summary>For the file and for what mods put in it. Numbers read back as the same bits.</summary>
    public static JsonSerializerOptions Options { get; } = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.SnakeCaseLower,
        RespectRequiredConstructorParameters = true,
        RespectNullableAnnotations = true,
        WriteIndented = true,
        // Names in any alphabet as they are, for whoever opens the file. It is on no web page.
        Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
        Converters = { new JsonStringEnumConverter(JsonNamingPolicy.SnakeCaseLower, allowIntegerValues: false) },
    };

    /// <summary>
    /// What makes a file of one format into the next: the first from 1 to 2, the second from 2
    /// to 3, and so on. One is added with every change of <see cref="Format"/>, and none ever goes.
    /// </summary>
    public static IReadOnlyList<Action<JsonObject>> Upgrades { get; } = [SaveUpgrades.IntoOrbit, SaveUpgrades.AboutABody, SaveUpgrades.WithLists];

    /// <summary>Brings a file up to the format after the last step.</summary>
    /// <param name="save">The file, changed in place.</param>
    /// <param name="format">Which it has, 1 or more.</param>
    /// <param name="steps"><see cref="Upgrades"/>.</param>
    public static void Upgrade(JsonObject save, int format, IReadOnlyList<Action<JsonObject>> steps)
    {
        for (; format <= steps.Count; ++format)
        {
            steps[format - 1](save);
            save["format"] = format + 1;
        }
    }

    /// <summary>
    /// Reads one of a mod's entries into its type, by the rules of <see cref="SaveFitter"/>. An
    /// entry that does not read at all is as in <paramref name="start"/> whole.
    /// </summary>
    /// <param name="from">Where the entry is, or null.</param>
    /// <param name="name">Its name there.</param>
    /// <param name="start">What it is in a new game.</param>
    /// <param name="log">Told of what does not fit.</param>
    /// <param name="where">Whose it is, for the log.</param>
    public static T Read<T>(JsonObject? from, string name, T start, ModLog log, string where) where T : notnull
    {
        ArgumentException.ThrowIfNullOrEmpty(name);
        if (from is null || !from.TryGetPropertyValue(name, out JsonNode? saved))
        {
            return start;
        }
        var fitter = new SaveFitter(Options);
        JsonNode? fitted = fitter.Fit(typeof(T), saved, JsonSerializer.SerializeToNode(start, Options), name);
        void Tell(string what, IReadOnlyList<string> which)
        {
            if (which.Count > 0)
            {
                log.Warn($"the save of {where} {what}: {string.Join(", ", which)}");
            }
        }
        Tell("has what the game no longer does, left out", fitter.Dropped);
        Tell("has what does not read, and is as new", fitter.Replaced);
        Tell("lacks what has no default, and is 0 or empty", fitter.Filled);
        try
        {
            return fitted is null ? start : fitted.Deserialize<T>(Options) ?? start;
        }
        catch (JsonException e)
        {
            log.Warn($"\"{name}\" of {where} does not read, and is as in a new game: {e.Message}");
            return start;
        }
    }
}
