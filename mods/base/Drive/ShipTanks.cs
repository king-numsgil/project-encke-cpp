using Encke.Base.Ports;

namespace Encke.Base.Drive;

/// <summary>
/// What is in a ship's tanks, and so what she weighs. Everything that burns does it from
/// these, through ports.
/// </summary>
public sealed class ShipTanks
{
    private sealed class Port(string name, PropellantPortFile file)
    {
        public string Name { get; } = name;
        public PropellantPortFile File { get; } = file;
        public PropellantGauges Gauges { get; } = new(name);

        // What its gauge said when it was last looked at.
        public double Seen;
    }

    private readonly TanksFile _file;
    private readonly Port[] _ports;
    private readonly double _dryMass;

    // In kilograms.
    private double _neon;
    private double _pellets;

    /// <summary>Tanks as the game begins.</summary>
    /// <param name="file">What they hold, checked by <see cref="Check"/>.</param>
    /// <param name="mass">The whole ship's as the game begins, in kilograms, what is in the tanks included.</param>
    /// <param name="ports">What takes from them, by name.</param>
    public ShipTanks(TanksFile file, double mass, IEnumerable<KeyValuePair<string, PropellantPortFile>> ports)
    {
        _file = file;
        _ports = [.. ports.Select(p => new Port(p.Key, p.Value))];
        _neon = file.Neon.Contents;
        _pellets = file.Pellets.Contents;
        _dryMass = mass - _neon - _pellets;
    }

    /// <summary>What a save has of them.</summary>
    /// <param name="Neon">In kilograms.</param>
    /// <param name="Pellets">In kilograms.</param>
    /// <param name="Seen">How much each port had said it used, when that was last taken out, by its name.</param>
    public sealed record State(double Neon, double Pellets, Dictionary<string, double> Seen);

    /// <summary>How they are now, for a save.</summary>
    public State Save() => new(_neon, _pellets, _ports.ToDictionary(p => p.Name, p => p.Seen));

    /// <summary>Goes on from a save. What no longer fits in a tank is lost.</summary>
    /// <param name="state">With the ports that <see cref="Save"/> gives.</param>
    public void Restore(State state)
    {
        _neon = Math.Clamp(state.Neon, 0, _file.Neon.Capacity);
        _pellets = Math.Clamp(state.Pellets, 0, _file.Pellets.Capacity);
        foreach (Port port in _ports)
        {
            port.Seen = state.Seen.GetValueOrDefault(port.Name);
        }
    }

    /// <summary>What the ship weighs now, in kilograms.</summary>
    public double Mass => _dryMass + _neon + _pellets;

    /// <summary>Whether a ship's file makes sense.</summary>
    /// <param name="file">Its tanks.</param>
    /// <param name="mass">The whole ship's, in kilograms, what is in them included.</param>
    /// <exception cref="InvalidDataException">It does not.</exception>
    public static void Check(TanksFile file, double mass)
    {
        foreach (TankFile tank in (TankFile[])[file.Neon, file.Pellets])
        {
            if (!(tank.Capacity > 0 && tank.Contents >= 0 && tank.Contents <= tank.Capacity && tank.Reserve >= 0 && tank.Reserve <= tank.Capacity))
            {
                throw new InvalidDataException("its tanks make no sense: one cannot hold its contents or its reserve");
            }
        }
        if (!(file.Neon.Contents + file.Pellets.Contents < mass))
        {
            throw new InvalidDataException("its tanks make no sense: what is in them weighs more than the ship");
        }
    }

    /// <summary>Goes on by a tick of the <see cref="Power.SystemClock"/>, before all that burns: takes out what that has used since the last.</summary>
    /// <param name="ship">The same ship every time.</param>
    public void Tick(SimShip ship)
    {
        foreach (Port port in _ports)
        {
            double used = ship.Gauge(port.Gauges.Used)!.Value;
            double takes = Math.Min(Math.Max(0, used - port.Seen), LeftFor(port));
            port.Seen = used;
            if (port.File.Tank == Tank.Neon)
            {
                _neon -= takes;
            }
            else
            {
                _pellets -= takes;
            }
        }
        Tell(ship);
    }

    /// <summary>Sets the gauges to how the tanks are.</summary>
    /// <param name="ship">The same ship every time.</param>
    public void Tell(SimShip ship)
    {
        ship.SetGauge(TankNames.ShipMass, Mass);
        ship.SetGauge(TankNames.Neon, _neon);
        ship.SetGauge(TankNames.NeonFull, _file.Neon.Capacity);
        ship.SetGauge(TankNames.NeonReserve, _file.Neon.Reserve);
        ship.SetGauge(TankNames.Pellets, _pellets);
        ship.SetGauge(TankNames.PelletsFull, _file.Pellets.Capacity);
        foreach (Port port in _ports)
        {
            ship.SetGauge(port.Gauges.Left, LeftFor(port));
        }
    }

    // What a port may still take: all of the tank, or what is over its reserve.
    private double LeftFor(Port port)
    {
        (double contents, TankFile tank) = port.File.Tank == Tank.Neon ? (_neon, _file.Neon) : (_pellets, _file.Pellets);
        return port.File.Reserve ? contents : Math.Max(0, contents - tank.Reserve);
    }
}
