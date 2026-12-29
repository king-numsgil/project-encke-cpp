namespace Encke.ModHost;

/// <summary>The mods' simulation halves, for one game.</summary>
internal sealed unsafe class SimSession
{
    private readonly LoadedMods _mods;
    private readonly List<(ModContext Mod, ISimMod Instance)> _halves = [];

    // As many as there have been ships at once, used again every step.
    private SimShip[] _ships = [];

    private SimSession(LoadedMods mods) => _mods = mods;

    /// <summary>What the client halves send.</summary>
    public CommandQueue Commands { get; } = new();

    /// <summary>What the ships' panels, displays and systems talk through.</summary>
    public ShipBus Bus { get; private set; } = new();

    /// <summary>Creates every mod's <see cref="ISimMod"/>, in load order, which build the world between them.</summary>
    /// <param name="mods">The mods.</param>
    /// <param name="scene">Which scene to start in.</param>
    /// <returns>The session, or null if one threw, which the engine has been told.</returns>
    public static SimSession? Start(LoadedMods mods, string scene)
    {
        var session = new SimSession(mods);
        var world = new SimWorld(scene);
        session.Bus = world.Bus;
        session.Bus.Listen(session.Commands);
        foreach (ModHalf half in mods.SimHalves)
        {
            try
            {
                var instance = (ISimMod)Activator.CreateInstance(half.Type)!;
                instance.OnSimStart(new SimContext(half.Mod, session.Commands, world));
                session._halves.Add((half.Mod, instance));
            }
            catch (Exception e)
            {
                Engine.Fault(new FaultReport($"starting its simulation half, {half.Type.FullName}", mods.Describe(half.Mod.Id), e)
                    .Mods(mods.Found).ToString());
                return null;
            }
        }
        world.Close();
        session.Commands.Seal();
        return session;
    }

    /// <summary>Delivers the commands that wait and steps every mod.</summary>
    /// <returns>Whether none threw. If one did, the engine has been told, and the game is to stop.</returns>
    public bool Step(Wire.SimStep* step)
    {
        int count = step->ShipCount;
        if (_ships.Length < count)
        {
            int before = _ships.Length;
            Array.Resize(ref _ships, count);
            for (int i = before; i < count; ++i)
            {
                _ships[i] = new SimShip { Knobs = Bus.Sim.Knobs, Gauges = Bus.Sim.Gauges };
            }
        }
        for (int i = 0; i < count; ++i)
        {
            _ships[i].Begin(in step->Ships[i]);
        }

        try
        {
            Commands.Deliver();
        }
        catch (Exception e)
        {
            CommandChannel? channel = Commands.Delivering;
            Fault($"handling the command {channel?.FullName}", channel?.ModId, e, step);
            return false;
        }

        var view = new SimStep(step->Number, step->Seconds, _ships.AsSpan(0, count));

        // All of them, before any steps: the first flies ships by what the last says.
        OpenControls(count, true);
        foreach ((ModContext mod, ISimMod instance) in _halves)
        {
            try
            {
                instance.OnControls(in view);
            }
            catch (Exception e)
            {
                Fault("working the ships' controls", mod.Id, e, step);
                return false;
            }
        }
        OpenControls(count, false);

        foreach ((ModContext mod, ISimMod instance) in _halves)
        {
            try
            {
                instance.OnStep(in view);
            }
            catch (Exception e)
            {
                Fault("stepping the simulation", mod.Id, e, step);
                return false;
            }
        }

        for (int i = 0; i < count; ++i)
        {
            _ships[i].End(ref step->Ships[i]);
        }
        Bus.Publish();
        return true;
    }

    private void OpenControls(int ships, bool open)
    {
        foreach (SimShip ship in _ships.AsSpan(0, ships))
        {
            ship.ControlsOpen = open;
        }
    }

    private void Fault(string what, string? modId, Exception e, Wire.SimStep* step)
    {
        FaultReport report = new FaultReport(what, modId is null ? null : _mods.Describe(modId), e)
            .Section($"simulation step {step->Number}, {step->Seconds} s");
        foreach (SimShip ship in _ships.AsSpan(0, step->ShipCount))
        {
            report.Line($"{ship.Id}: velocity {ship.Velocity} m/s, spin {ship.Spin} rad/s, throttle {ship.Throttle}{(ship.Boost ? " boosted" : "")}, assist {(ship.Assist ? "on" : "off")}");
        }
        Engine.Fault(report.Mods(_mods.Found).ToString());
    }
}
