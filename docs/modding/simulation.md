# Rules, input and commands

This guide builds `horn`: the pilot presses a button and the ship's horn sounds,
unless it is still resting from the last time. All of it is in
[`examples/horn/`](examples/horn/). Read [Your first mod](first-mod.md) before
this.

## Two halves

The horn has a button, which is one player's, and a rule, which is everyone's. So
the mod has two classes:

- `HornClientMod`, an `IClientMod`, is the **client half**. It runs on the
  player's computer, once a frame. It sees their controls and draws their
  displays, and changes nothing in the game.
- `HornSimMod`, an `ISimMod`, is the **simulation half**. It runs sixty times in a
  second of game time, however fast the screen is drawn. It holds the rules and
  the state, and sees no keys and no screen.

When Encke has multiplayer, the simulation half will run on the host alone, for
all players at once. A mod split this way will not need to change.

The client half talks to the simulation half in one way: it sends **commands**.

## A command

```csharp
public readonly record struct SoundHorn(ShipId Ship);
```

It is a struct with nothing in it but numbers, bools and other such structs,
because it will have to cross a network one day. Ships and players go by id.

## Asking

```csharp
public sealed class HornClientMod : IClientMod
{
    private InputAction _button = null!;
    private CommandSender<SoundHorn> _sound = null!;

    public void OnClientStart(ClientContext context)
    {
        // An action, not a key: the player decides which key it is.
        _button = context.Input.Action("boost");
        _sound = context.Commands.Sender<SoundHorn>("sound");
    }

    public void OnInput(in PlayerInput input)
    {
        if (_button.Fired > 0 && input.Ship != ShipId.None)
        {
            _sound.Send(new SoundHorn(input.Ship));
        }
    }
}
```

`OnInput` is called every frame. An `InputAction` has:

| | |
| --- | --- |
| `X`, `Y`, `Z` | its value: -1 to 1 for a lever or a stick, 0 or 1 for a button |
| `Active` | whether it is held, or off its centre |
| `Fired` | how many times it was pressed since the last frame |

The actions there are, with their names, are in `assets/input/default.json`. A mod
cannot add its own yet, which is why the horn borrows `boost`.

## Deciding

```csharp
public sealed class HornSimMod : ISimMod
{
    private ModLog _log = null!;
    private HornConfig _config = null!;

    // The game's state is in fields: a new game makes a new object.
    private double _rest;

    public void OnSimStart(SimContext context)
    {
        _log = context.Mod.Log;
        _config = context.Mod.ReadJson<HornConfig>("config/horn.json");
        context.Commands.Handle<SoundHorn>("sound", Sound);

        // A game that goes on from a save has what OnSave wrote, and a new one has none.
        _rest = context.Saved?.Read("rest", 0.0) ?? 0;
    }

    public void OnSave(SaveWriter save) => save.Write("rest", _rest);

    // Called before a step, for every such command since the last.
    private void Sound(PlayerId from, in SoundHorn command)
    {
        // The player asks, and the rules answer.
        if (_rest > 0)
        {
            return;
        }
        _rest = _config.RestSeconds;
        _log.Info($"{from} sounds the horn of {command.Ship}");
    }

    public void OnStep(in SimStep step)
    {
        // Time is counted in steps, never by a clock.
        _rest = Math.Max(0, _rest - step.Seconds);
    }
}
```

A command is a request. The game says who it is `from`, so that is true; the rest
is whatever the sender put in it. Check it: the game's own mod moves a ship's
controls only for the player in its seat (`mods/base/Flight/Helm.cs`).

`OnSave` keeps the rest through a save: [Keeping state in a save](saves.md).

## Tuning values

`ReadJson` reads a file of your mod's into a type of yours:

```csharp
public sealed record HornConfig(double RestSeconds);
```

```json
// The horn's tuning values, read as a game begins.
{
    // Seconds before it can sound again.
    "rest_seconds": 2.0
}
```

A key that is missing, unknown or of the wrong kind stops the game and says which.
Other mods can [patch](patches.md) the file, and `ReadJson` gives you the result.

## Flying a ship

`step.Ships` has every ship that can be flown, with its velocity and spin. Go
through it with `foreach` and find yours by its `Id`: in the first steps of a game
it is empty, until the ship's hull has loaded.

**A ship of the game's** you fly as its pilot does, by its controls. Before any mod's
`OnStep`, every mod's `OnControls` is called, in load order. The game puts what the pilot
asks in `ship.Controls`, and your mod, which has `base` in its `dependencies` and so comes
after it, may read and change that:

```csharp
public void OnControls(in SimStep step)
{
    foreach (SimShip ship in step.Ships)
    {
        // Full ahead, but only for a pilot who lets go of the lever.
        if (_cruising && ship.Controls.Thrust == 0)
        {
            ship.Controls = ship.Controls with { Thrust = 1 };
        }
    }
}
```

- `Controls` starts anew every step, so set it in each step in which you want something.
- Whoever comes last has the last word. If two mods change one ship, the one that loads later
  sees what the other asked.
- It is what a pilot could ask and no more. The torch still has to be started, fed and cooled,
  and without avionics nothing answers. The instruments show the lever as you set it.
- `Turn` is pitch, yaw and roll. With `Assist` on it asks for a turn rate, and a centred one
  stops the turn. `ship.Rotation` says which way the ship points, `ship.Velocity` which way it
  goes and `ship.Spin` how it turns.
- Set anywhere but in `OnControls`, it throws: the ship may have been flown already.

[An autopilot](autopilot.md) builds one that turns the ship.

**A ship your code adds**, through `SimContext.World`, is yours to fly. In `OnStep`, `Fly`
says what its engines do for that step. A second call for one ship in a step throws, and the
game makes the first for each ship in its scenes. Fly yours by its `Controls` if other mods
are to have a say.

## Three rules

**The same flight must come out the same.** Encke repeats flights exactly, to test
itself, and a saved game should go on as it would have. In the simulation half use no
clock, no random numbers without a fixed seed, and do not go through a `HashSet` or
`Dictionary` where the order matters.

**Keep state in fields, not static ones.** Every game gets new objects of both
halves. Something static would leak from one game into the next.

**Make no garbage, and do not throw**, as for [display pages](display-pages.md). An
exception stops the game with a crash report.
