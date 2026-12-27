namespace Encke;

/// <summary>
/// A number that a ship's systems keep for its instruments and for each other: a
/// charge, a temperature. The simulation half sets it, with
/// <see cref="SimShip.SetGauge"/>, and everyone aboard reads the same.
/// </summary>
/// <remarks>A ship's gauges are in its <see cref="ShipPlan.Gauges"/>. Each is 0 until it is first set.</remarks>
public sealed class Gauge
{
    private readonly ShipId _ship;
    private readonly int _place;
    private readonly List<ShipUpdate>? _changes;

    internal Gauge(string name, ShipId ship, int place, List<ShipUpdate>? changes)
    {
        Name = name;
        _ship = ship;
        _place = place;
        _changes = changes;
    }

    /// <summary>Its own among the ship's gauges and knobs, such as <c>power_draw</c>.</summary>
    public string Name { get; }

    /// <summary>What it reads, in whatever unit the system that sets it says. Never infinite, and always a number.</summary>
    public double Value { get; private set; }

    internal void Set(double value)
    {
        if (value != Value)
        {
            Value = value;
            _changes?.Add(new ShipUpdate(_ship, UpdateKind.Gauge, _place, value));
        }
    }
}

/// <summary>The gauges of every ship, at one end of the <see cref="ShipBus"/>.</summary>
/// <param name="changes">Where to write down each that changes, or null.</param>
internal sealed class ShipGauges(List<ShipUpdate>? changes = null)
{
    // Looked up, and never gone through.
    private readonly Dictionary<ShipId, Gauge[]> _ships = [];

    public void Add(ShipId ship, IReadOnlyList<string> names) => _ships.Add(ship, [.. names.Select((n, i) => new Gauge(n, ship, i, changes))]);

    /// <summary>A ship's, in the order of its plan.</summary>
    public ReadOnlySpan<Gauge> Of(ShipId ship) => _ships.TryGetValue(ship, out Gauge[]? gauges) ? gauges : [];

    /// <summary>A ship's gauge by its name, or null.</summary>
    public Gauge? Find(ShipId ship, string name)
    {
        // No lambda, which would be garbage: pages ask every frame.
        foreach (Gauge gauge in Of(ship))
        {
            if (gauge.Name == name)
            {
                return gauge;
            }
        }
        return null;
    }
}
