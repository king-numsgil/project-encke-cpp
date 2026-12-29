namespace Encke.Base.Ports;

// How a module's ports are written in its file, under "ports": what it takes from the
// ship and gives her. Each has a name, and is worked through gauges called after that:
// PortGauges.cs. modules/vera_rubin_torch.json has one of every kind.

/// <summary>What a module connects to the ship by. A port's name is its own among those of its kind.</summary>
/// <param name="Power">Its connections to the buses, or none.</param>
/// <param name="Heat">Where its heat goes into the ship's cooling, or none.</param>
/// <param name="Propellant">Its pipes from the ship's tanks, or none.</param>
public sealed record PortsFile(
    OrderedDictionary<string, PowerPortFile>? Power = null, OrderedDictionary<string, HeatPortFile>? Heat = null,
    OrderedDictionary<string, PropellantPortFile>? Propellant = null);

/// <summary>One of a ship's two buses.</summary>
public enum PowerBus
{
    /// <summary>Banks 1 and 3 are on it.</summary>
    A = 0,

    /// <summary>Banks 2 and 4 are on it.</summary>
    B = 1,
}

/// <summary>One of a ship's tanks.</summary>
public enum Tank
{
    /// <summary>Neon, which thickens an exhaust and cools the candles.</summary>
    Neon = 0,

    /// <summary>The torch's fuel.</summary>
    Pellets = 1,
}

/// <summary>A connection to a bus, for a load, a source or both. It goes by <see cref="PowerGauges"/>.</summary>
/// <param name="Bus">Which.</param>
/// <param name="Breaker">The knob that connects it while it is on, one of the ship's or the module's, or none for one that always is.</param>
/// <param name="Cells">Whether the emergency battery may feed it as well as the banks. That gives little, and too much of a load browns out the bus.</param>
public sealed record PowerPortFile(PowerBus Bus, string? Breaker = null, bool Cells = false);

/// <summary>Where heat goes into the ship's cooling. It goes by <see cref="HeatGauges"/>.</summary>
/// <param name="MostHeld">The heat that the module can hold of what the cooling does not take, in joules, before it trips.</param>
public sealed record HeatPortFile(double MostHeld);

/// <summary>A pipe from one of the ship's tanks. It goes by <see cref="PropellantGauges"/>.</summary>
/// <param name="Tank">Which.</param>
/// <param name="Reserve">Whether it may take what the tank keeps for landing on, too.</param>
public sealed record PropellantPortFile(Tank Tank, bool Reserve = false);

/// <summary>Every port of a ship, all her modules' and her own systems' together, in the order they are gone through.</summary>
public sealed class ShipPorts
{
    /// <summary>Those to the buses, by name.</summary>
    public OrderedDictionary<string, PowerPortFile> Power { get; } = [];

    /// <summary>Those into the cooling, by name.</summary>
    public OrderedDictionary<string, HeatPortFile> Heat { get; } = [];

    /// <summary>Those from the tanks, by name.</summary>
    public OrderedDictionary<string, PropellantPortFile> Propellant { get; } = [];

    /// <summary>The gauges of all of them, for the ship's plan.</summary>
    public IEnumerable<string> Gauges =>
        [
            .. Power.Keys.SelectMany(n => new PowerGauges(n).All), .. Heat.Keys.SelectMany(n => new HeatGauges(n).All),
            .. Propellant.Keys.SelectMany(n => new PropellantGauges(n).All),
        ];
}
