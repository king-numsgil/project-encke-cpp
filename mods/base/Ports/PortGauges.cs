namespace Encke.Base.Ports;

// The gauges that a port is worked through, called after it: a power port "torch" has
// "torch_draw" and so on. The module's system sets some and the ship's systems the rest,
// ten times a second. Keep one of these in a field: making it makes strings.

/// <summary>The gauges of a <see cref="PowerPortFile"/>, by the port's name. The ship's <see cref="Power.PowerSystem"/> is at the other end.</summary>
/// <param name="port">The port's name.</param>
public sealed class PowerGauges(string port)
{
    /// <summary>What it takes from its bus, in watts. The module sets it, and it counts while <see cref="Feed"/> is over 0.</summary>
    public string Draw { get; } = $"{port}_draw";

    /// <summary>
    /// What it gives its bus, in watts. The module sets it. It carries the bus's load and
    /// charges the banks behind that, and counts for nothing while none is.
    /// </summary>
    public string Gives { get; } = $"{port}_gives";

    /// <summary>The most its bus can give at once, or both together if it is on both, in watts, while something feeds that and the breaker is on, or 0. The ship sets it.</summary>
    public string Feed { get; } = $"{port}_feed";

    /// <summary>What is in the banks behind it, all together, in joules, or 0. The ship sets it.</summary>
    public string Banks { get; } = $"{port}_banks";

    /// <summary>What is in the emptiest of those, in joules, or 0. The ship sets it.</summary>
    public string Emptiest { get; } = $"{port}_emptiest";

    /// <summary>All of them.</summary>
    public IReadOnlyList<string> All => [Draw, Gives, Feed, Banks, Emptiest];
}

/// <summary>The gauges of a <see cref="HeatPortFile"/>, by the port's name. The ship's <see cref="Cooling.CoolingSystem"/> is at the other end.</summary>
/// <param name="port">The port's name.</param>
public sealed class HeatGauges(string port)
{
    /// <summary>The heat it makes, in watts. The module sets it.</summary>
    public string Makes { get; } = $"{port}_makes";

    /// <summary>The most that the cooling could take of its heat, in watts, by what flows and what the other ports make. The ship sets it.</summary>
    public string Cooled { get; } = $"{port}_cooled";

    /// <summary>How much heat it holds that the cooling has not taken, 0 to 1. The ship sets it.</summary>
    public string Held { get; } = $"{port}_heat";

    /// <summary>1 once that was all it can hold, until the cooling's RESET, or 0. The ship sets it, and the module has to stop by itself.</summary>
    public string Trip { get; } = $"{port}_trip";

    /// <summary>All of them.</summary>
    public IReadOnlyList<string> All => [Makes, Cooled, Held, Trip];
}

/// <summary>The gauges of a <see cref="PropellantPortFile"/>, by the port's name. The ship's <see cref="Drive.ShipTanks"/> are at the other end.</summary>
/// <param name="port">The port's name.</param>
public sealed class PropellantGauges(string port)
{
    /// <summary>
    /// All that it has used since the game began, in kilograms. The module sets it, and
    /// only ever adds to it, in any step. The tanks take what came on top since they last looked.
    /// </summary>
    public string Used { get; } = $"{port}_used";

    /// <summary>What it may still take, in kilograms. The ship sets it.</summary>
    public string Left { get; } = $"{port}_left";

    /// <summary>Both.</summary>
    public IReadOnlyList<string> All => [Used, Left];
}
