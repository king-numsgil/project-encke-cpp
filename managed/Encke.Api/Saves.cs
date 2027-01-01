using System.Text.Json;
using System.Text.Json.Nodes;

namespace Encke;

/// <summary>
/// Where a mod's simulation half writes down what it keeps, in
/// <see cref="ISimMod.OnSave"/>. It gets the same back from <see cref="SimContext.Saved"/>.
/// </summary>
/// <remarks>
/// The game saves where every ship is, how she moves, and how her knobs, gauges and
/// displays stand, for all mods. Only what a mod has in fields of its own goes here.
/// Whatever is written is turned into JSON there and then: records of numbers, bools,
/// text, enums, arrays, dictionaries and other such records. Keys are the type's names in
/// <c>snake_case</c>.
/// </remarks>
public sealed class SaveWriter
{
    private readonly string _mod;
    private readonly SaveDocument _document;

    internal SaveWriter(string mod, SaveDocument document)
    {
        _mod = mod;
        _document = document;
    }

    /// <summary>Writes something that is no ship's.</summary>
    /// <typeparam name="T">A record, best.</typeparam>
    /// <param name="name">What to call it, once in a save. Other mods may use the same.</param>
    /// <param name="state">What to write.</param>
    /// <exception cref="ArgumentException">There is one of that name, or a number in it is infinite or not a number.</exception>
    /// <exception cref="NotSupportedException">It is of a type that JSON cannot hold.</exception>
    public void Write<T>(string name, T state) where T : notnull => Write(_document.State, name, state);

    /// <summary>Writes something that is a ship's, whichever mod's she is. It goes where she goes.</summary>
    /// <typeparam name="T">A record, best.</typeparam>
    /// <param name="ship">Which ship.</param>
    /// <param name="name">What to call it, once for a ship. Other mods may use the same.</param>
    /// <param name="state">What to write.</param>
    /// <exception cref="ArgumentException">There is no such ship, she has one of that name, or a number in it is infinite or not a number.</exception>
    /// <exception cref="NotSupportedException">It is of a type that JSON cannot hold.</exception>
    public void Write<T>(ShipId ship, string name, T state) where T : notnull
    {
        ShipDocument found = _document.Ships.Find(s => s.Id == ship.Value) ?? throw new ArgumentException($"there is no {ship} to save \"{name}\" of", nameof(ship));
        Write(found.State, name, state);
    }

    private void Write<T>(Dictionary<string, JsonObject> into, string name, T state)
    {
        ArgumentException.ThrowIfNullOrEmpty(name);
        if (!into.TryGetValue(_mod, out JsonObject? mine))
        {
            into.Add(_mod, mine = []);
        }
        if (mine.ContainsKey(name))
        {
            throw new ArgumentException($"\"{name}\" has been saved already", nameof(name));
        }
        mine.Add(name, JsonSerializer.SerializeToNode(state, SaveJson.Options));
    }
}

/// <summary>
/// For an array in a type that is saved: it always has as many items as in a new game, one
/// for each of something the game has, such as a ship's four banks. Items that the save
/// lacks are as in a new game, and those over that are left out. Without this, a list or an
/// array has the items that were saved, however many.
/// </summary>
[AttributeUsage(AttributeTargets.Parameter | AttributeTargets.Property)]
public sealed class FixedCountAttribute : Attribute;

/// <summary>The save that a game goes on from: its ships, and what this mod wrote in it.</summary>
/// <remarks>In <see cref="SimContext.Saved"/>, for use during <see cref="ISimMod.OnSimStart"/>.</remarks>
public sealed class SavedGame
{
    private readonly string _mod;
    private readonly ModLog _log;
    private readonly SaveDocument _document;

    internal SavedGame(string mod, ModLog log, SaveDocument document)
    {
        _mod = mod;
        _log = log;
        _document = document;
        Ships = [.. document.Ships.Select(s => new SavedShip(mod, log, s))];
    }

    /// <summary>
    /// Every ship there was, any mod's. Put your own back, those whose
    /// <see cref="SavedShip.Mod"/> is yours, with <see cref="SimWorld.RestoreShip"/>, or they are gone.
    /// </summary>
    public IReadOnlyList<SavedShip> Ships { get; }

    /// <summary>What <see cref="SaveWriter.Write{T}(string, T)"/> wrote.</summary>
    /// <remarks>
    /// The save may be from an older version of your mod. A key that it does not have, or that
    /// does not read, is as in <paramref name="start"/>. In an item of a list it is the
    /// default its parameter has in the type, or else 0 or empty. A key that is no longer in
    /// the type is left out. The log tells of all but keys that had a start or a default.
    /// Lists and dictionaries have what was saved in them, but for a <see cref="FixedCountAttribute"/>.
    /// </remarks>
    /// <typeparam name="T">The type it was written as.</typeparam>
    /// <param name="name">What it was called.</param>
    /// <param name="start">What it is in a new game, returned if the save has none.</param>
    public T Read<T>(string name, T start) where T : notnull =>
        SaveJson.Read(_document.State.GetValueOrDefault(_mod), name, start, _log, "the game");
}

/// <summary>A ship in a <see cref="SavedGame"/>.</summary>
public sealed class SavedShip
{
    private readonly string _reader;
    private readonly ModLog _log;

    internal SavedShip(string reader, ModLog log, ShipDocument document)
    {
        _reader = reader;
        _log = log;
        Document = document;
    }

    internal ShipDocument Document { get; }

    /// <summary>Which ship. She keeps her id, so what a mod keeps by it still fits.</summary>
    public ShipId Id => new(Document.Id);

    /// <summary>The id of the mod that had put her in the world, whose it is to put her back.</summary>
    public string Mod => Document.Mod;

    /// <summary>Whether she could be flown.</summary>
    public bool Flown => Document.Flown;

    /// <summary>
    /// Whose she is, where she was, and how she moved, about the body named <see cref="Around"/>.
    /// Its own <see cref="ShipState.Around"/> is null: which body of this game that is,
    /// <see cref="SimWorld.RestoreShip"/> finds out.
    /// </summary>
    public ShipState State => new(new PlayerId(Document.Owner), new Pose(Document.Position, Document.Rotation), Document.Velocity, Document.Spin);

    /// <summary>The <see cref="CelestialBody.FullName"/> of the body that pulled on her, or null for none.</summary>
    public string? Around => Document.Around;

    /// <summary>What <see cref="SaveWriter.Write{T}(ShipId, string, T)"/> wrote of her, for this mod.</summary>
    /// <remarks>As for <see cref="SavedGame.Read"/>.</remarks>
    /// <typeparam name="T">The type it was written as.</typeparam>
    /// <param name="name">What it was called.</param>
    /// <param name="start">What it is in a new game, returned if the save has none.</param>
    public T Read<T>(string name, T start) where T : notnull => SaveJson.Read(Document.State.GetValueOrDefault(_reader), name, start, _log, Id.ToString());
}
