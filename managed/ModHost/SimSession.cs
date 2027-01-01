using Encke.Wire;

namespace Encke.ModHost;

/// <summary>The mods' simulation halves, for one game.</summary>
internal sealed unsafe class SimSession
{
    private readonly LoadedMods _mods;
    private readonly List<(ModContext Mod, ISimMod Instance)> _halves = [];

    // As many as there have been ships at once, used again every step.
    private SimShip[] _ships = [];

    // The world's ships, and the steps taken before this game was loaded.
    private readonly SimWorld _world;
    private readonly ulong _before;

    private SimSession(LoadedMods mods, SimWorld world, ulong before)
    {
        _mods = mods;
        _world = world;
        _before = before;
        Bus = world.Bus;
    }

    /// <summary>The game's planets and ships.</summary>
    public SimWorld World => _world;

    /// <summary>What the client halves send.</summary>
    public CommandQueue Commands { get; } = new();

    /// <summary>What the ships' panels, displays and systems talk through.</summary>
    public ShipBus Bus { get; }

    /// <summary>Creates every mod's <see cref="ISimMod"/>, in load order, which build the world between them.</summary>
    /// <param name="mods">The mods.</param>
    /// <param name="scene">Which scene to start in.</param>
    /// <param name="saved">What to go on from, or null for a new game.</param>
    /// <returns>The session, or null if one threw, which the engine has been told.</returns>
    public static SimSession? Start(LoadedMods mods, string scene, SaveDocument? saved = null)
    {
        var world = new SimWorld(scene, saved);
        var session = new SimSession(mods, world, saved?.Step ?? 0);
        session.Bus.Listen(session.Commands);
        foreach (ModHalf half in mods.SimHalves)
        {
            try
            {
                var instance = (ISimMod)Activator.CreateInstance(half.Type)!;
                world.Adding = half.Mod.Id;
                instance.OnSimStart(new SimContext(half.Mod, session.Commands, world, saved));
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
        foreach (ShipDocument ship in saved?.Ships ?? [])
        {
            if (!world.Placed.Any(p => p.Id.Value == ship.Id))
            {
                Engine.Log(LogLevel.Warn, "saves: ", $"{ship.Mod} did not put back its ship {ship.Id}, which is gone");
            }
        }
        // What was put back, for the first frame, which is drawn before any step.
        session.Bus.Publish();
        return session;
    }

    /// <summary>Writes the game down, between two steps.</summary>
    /// <param name="now">Every ship as it is, and as the number the steps this game has taken since it began or was loaded.</param>
    /// <param name="name">What the player calls the universe.</param>
    /// <returns>The game, or null if a mod threw, which the engine has been told.</returns>
    public SaveDocument? Save(Wire.SimStep* now, string name)
    {
        var ships = new List<ShipDocument>();
        foreach (SimWorld.PlacedShip placed in _world.Placed)
        {
            ShipState state = placed.State;
            for (int i = 0; i < now->ShipCount; ++i)
            {
                if (now->Ships[i].Ship == placed.Id.Value)
                {
                    state = StateOf(in now->Ships[i], placed.State.Owner, _world.BodyAt(now->Ships[i].Around));
                }
            }
            var knobs = new Dictionary<string, string>();
            foreach (Knob knob in Bus.Sim.Knobs.Of(placed.Id))
            {
                knobs.Add(knob.Name, knob.Position);
            }
            var gauges = new Dictionary<string, double>();
            foreach (Gauge gauge in Bus.Sim.Gauges.Of(placed.Id))
            {
                gauges.Add(gauge.Name, gauge.Value);
            }
            var pages = new Dictionary<string, string?>();
            var scrolls = new Dictionary<string, List<ListScroll>>();
            foreach (ShipDisplay display in Bus.Sim.Displays.Of(placed.Id))
            {
                pages.Add(display.Name, display.Page);
                if (display.Scrolls.Count > 0)
                {
                    scrolls.Add(display.Name, [.. display.Scrolls]);
                }
            }
            ships.Add(new ShipDocument(placed.Id.Value, placed.Mod, state.Owner.Value, placed.Flown, state.Around?.FullName,
                state.Pose.Position, state.Pose.Rotation, state.Velocity, state.Spin, knobs, gauges, pages, scrolls, []));
        }
        var document = new SaveDocument(SaveJson.Format, name, DateTime.UtcNow, _world.Scene, _before + now->Number, _world.ClockBefore + now->Clock,
            _mods.Found.ToDictionary(m => m.Id, m => m.Manifest.Version.ToString()), _world.LastShip, ships, []);
        foreach ((ModContext mod, ISimMod instance) in _halves)
        {
            try
            {
                instance.OnSave(new SaveWriter(mod.Id, document));
            }
            catch (Exception e)
            {
                Engine.Fault(new FaultReport("saving the game", _mods.Describe(mod.Id), e).Mods(_mods.Found).ToString());
                return null;
            }
        }
        return document;
    }

    // The physics' rotations are of length 1 to seven digits or so, and are made so to all.
    private static ShipState StateOf(in Wire.ShipStep ship, PlayerId owner, CelestialBody? around)
    {
        double length = Math.Sqrt(ship.RotationW * ship.RotationW + ship.RotationX * ship.RotationX + ship.RotationY * ship.RotationY + ship.RotationZ * ship.RotationZ);
        var rotation = length > 0
            ? new Quat(ship.RotationW / length, ship.RotationX / length, ship.RotationY / length, ship.RotationZ / length)
            : Quat.Identity;
        return new ShipState(owner, new Pose(new Vec3(ship.PositionX, ship.PositionY, ship.PositionZ), rotation),
            new Vec3(ship.VelocityX, ship.VelocityY, ship.VelocityZ), new Vec3(ship.SpinX, ship.SpinY, ship.SpinZ), around);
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
            _ships[i].Begin(in step->Ships[i], _world.BodyAt(step->Ships[i].Around));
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

        var view = new SimStep(_before + step->Number, step->Seconds, _ships.AsSpan(0, count));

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
