# Keeping state in a save

A player can save and leave at any moment. This guide makes the horn of
[Rules, input and commands](simulation.md) remember, through that, how long it still has to
rest. All of it is in [`examples/horn/`](examples/horn/).

## What is saved without you

For every ship, yours included, Encke saves:

- where she is, how she moves and whose she is;
- how her knobs stand and what her gauges read;
- which page each of her displays shows.

A mod whose state is all in knobs and gauges has nothing to do. The [autopilot](autopilot.md) is
one: its only state is the switch it adds. What you keep in **fields** is lost, unless you save it.

## Writing and reading

The horn has one field, `_rest`. Write it in `OnSave`, and read it as a game starts:

```csharp
public void OnSimStart(SimContext context)
{
    // A game that goes on from a save has what OnSave wrote, and a new one has none.
    _rest = context.Saved?.Read("rest", 0.0) ?? 0;
}

public void OnSave(SaveWriter save) => save.Write("rest", _rest);
```

`OnSave` is called between two steps, and the game goes on after it: change nothing there.
`context.Saved` is null in a new game. The second argument of `Read` is what to start with
if the save has nothing of that name, as when your mod was installed after it was made.

Names are your mod's own. Another mod can use the same.

## More than a number

Use a record. It becomes JSON, with keys in `snake_case`:

```csharp
public sealed record HornState(double Rest, int Sounded);

save.Write("horn", new HornState(_rest, _sounded));
HornState state = context.Saved.Read("horn", new HornState(0, 0));
```

Numbers, bools, text, enums, arrays, dictionaries with text for keys, `Vec3`, `Quat` and other
records all work. A number that is infinite or not a number throws.

Something that belongs to a ship goes with her: `save.Write(ship, "horn", state)`, and to read it,
go through `context.Saved.Ships`, find her by `Id`, and call `Read` on her.

## When your mod changes

Players will load saves from older versions of your mod:

- A key the save lacks, or whose value no longer reads as what it is now, is as in what you gave
  `Read` to start with. The rest is as saved.
- A key your record no longer has is dropped.
- A list, an array or a dictionary has the items that were saved, however many you start with.

The log says what was dropped or did not read. So removing keys needs no work, and adding one needs
none either, but for one case: **an item of a list** has nothing to start from. Give a key that you
add there a default:

```csharp
public sealed record Passenger(string Name, double Fare, string Mood = "calm");
```

Without one it is 0, false or empty in the items of older saves, and the log says so.

An array with one item for each of something your mod has, such as the four banks of a ship, is
different: it must never be longer or shorter than you expect. Mark it, and it always has as many
items as the one you start with:

```csharp
public sealed record PowerState([FixedCount] double[] Banks);
```

Renaming a key loses its value. Check what you read against your own limits: a tank may have become
smaller since.

A save made with your mod does not load without it. Encke tells the player which mod is missing.

## Ships of your own

If your code adds ships through `SimContext.World`, put them back yourself. In a game with
`context.Saved`, go through its `Ships`, and for each whose `Mod` is your mod's id call
`World.RestoreShip` with her plan, in place of adding her. One you do not put back is gone, with a
warning in the log. The game's own mod does this in `mods/base/World/SceneBuilder.cs`.

Add your planets and moons first, new game or not, and keep the names you give `AddBody`. A ship is
saved with the name of the body she is about and her place from its centre. Without that body,
`RestoreShip` puts her at that place in the world's frame, where nothing may pull on her. The time
that went by is saved too, and your moons go on from where they had got to.
