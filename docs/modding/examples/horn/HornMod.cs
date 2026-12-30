using Encke;

namespace Horn;

// What the client half asks of the simulation half: sound this ship's horn.
public readonly record struct SoundHorn(ShipId Ship);

// config/horn.json. The key for RestSeconds is "rest_seconds".
public sealed record HornConfig(double RestSeconds);

// The client half, on the player's computer: it reads the button and asks.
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

// The simulation half, which decides. With several players it runs once, on
// the host, for all of them.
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
