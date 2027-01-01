namespace Encke;

/// <summary>What an update is about.</summary>
internal enum UpdateKind
{
    Knob,
    Gauge,
    Page,
    Scroll,
}

/// <summary>Something on a ship that changed.</summary>
/// <param name="Ship">Whose.</param>
/// <param name="Kind">What <paramref name="Place"/> counts.</param>
/// <param name="Place">Which, in the order of the ship's plan.</param>
/// <param name="Value">A knob's position by its place, a gauge's value, or how far a list has scrolled.</param>
/// <param name="Page">The full name of the page a display shows, or that the list is on.</param>
/// <param name="List">The list's name.</param>
internal readonly record struct ShipUpdate(ShipId Ship, UpdateKind Kind, int Place, double Value = 0, string? Page = null, string? List = null);

/// <summary>
/// One end's copy of what is on the bus: every ship's knobs, gauges and displays.
/// </summary>
/// <param name="changes">Where each change is written down for the other end, or null at the end that only hears of them.</param>
internal sealed class ShipSignals(List<ShipUpdate>? changes = null)
{
    public ShipKnobs Knobs { get; } = new(changes);
    public ShipGauges Gauges { get; } = new(changes);
    public ShipDisplays Displays { get; } = new(changes);

    // Looked up, and never gone through.
    private readonly Dictionary<ShipId, Gauge[][]> _glows = [];

    /// <summary>For each of a ship's materials that glow, in the order of its plan, the gauge of all of it or the four of its quarters.</summary>
    public ReadOnlySpan<Gauge[]> GlowsOf(ShipId ship) => _glows.TryGetValue(ship, out Gauge[][]? glows) ? glows : [];

    private readonly Dictionary<ShipId, (ShipMovePlan, Gauge)[]> _moves = [];
    private readonly Dictionary<ShipId, PlumeGauges[]> _plumes = [];

    /// <summary>What a plume goes by, as <see cref="ShipPlumePlan"/> names them.</summary>
    public readonly record struct PlumeGauges(Gauge Strength, Gauge? Neon, Gauge? Pulses);

    /// <summary>Each of a ship's parts that move, in the order of its plan, and the gauge it goes by.</summary>
    public ReadOnlySpan<(ShipMovePlan Plan, Gauge Gauge)> MovesOf(ShipId ship) => _moves.TryGetValue(ship, out (ShipMovePlan, Gauge)[]? moves) ? moves : [];

    /// <summary>What each of a ship's plumes goes by, in the order of its plan.</summary>
    public ReadOnlySpan<PlumeGauges> PlumesOf(ShipId ship) => _plumes.TryGetValue(ship, out PlumeGauges[]? plumes) ? plumes : [];

    public void Add(
        ShipId ship, IReadOnlyList<KnobPlan> knobs, IReadOnlyList<string> gauges, IReadOnlyList<ShipDisplayPlan> displays, IReadOnlyList<ShipDomePlan> domes,
        IReadOnlyList<ShipGlowPlan>? glows = null, IReadOnlyList<ShipMovePlan>? moves = null, IReadOnlyList<ShipPlumePlan>? plumes = null)
    {
        Knobs.Add(ship, knobs);
        Gauges.Add(ship, gauges);
        Displays.Add(ship, displays, domes, Knobs, Gauges);

        // Each is there: SimWorld has checked the names.
        Gauge? Named(string? name) => name is null ? null : Gauges.Find(ship, name);
        _glows.Add(ship, [.. (glows ?? []).Select(g => g.Gauges.Select(n => Named(n)!).ToArray())]);
        _moves.Add(ship, [.. (moves ?? []).Select(m => (m, Named(m.Gauge)!))]);
        _plumes.Add(ship, [.. (plumes ?? []).Select(p => new PlumeGauges(Named(p.Strength)!, Named(p.Neon), Named(p.Pulses)))]);
    }
}

/// <summary>
/// What a ship's panels, displays and systems talk through. Panels push changes, which
/// are commands (<see cref="CommandQueue"/>); the simulation decides, and pushes an
/// update for each thing that changed. Neither end sees the other's objects, so the
/// two can be on different computers.
/// </summary>
internal sealed class ShipBus
{
    private readonly List<ShipUpdate> _updates = [];

    public ShipBus() => Sim = new ShipSignals(_updates);

    /// <summary>The simulation's copy, which is the one that counts.</summary>
    public ShipSignals Sim { get; }

    /// <summary>The client halves', as the updates have left it.</summary>
    public ShipSignals Client { get; } = new();

    /// <summary>Puts a ship on it, at both ends.</summary>
    public void Add(
        ShipId ship, IReadOnlyList<KnobPlan> knobs, IReadOnlyList<string> gauges, IReadOnlyList<ShipDisplayPlan> displays, IReadOnlyList<ShipDomePlan> domes,
        IReadOnlyList<ShipGlowPlan>? glows = null, IReadOnlyList<ShipMovePlan>? moves = null, IReadOnlyList<ShipPlumePlan>? plumes = null)
    {
        Sim.Add(ship, knobs, gauges, displays, domes, glows, moves, plumes);
        Client.Add(ship, knobs, gauges, displays, domes, glows, moves, plumes);
    }

    /// <summary>Takes the panels' changes from now on. Before the queue is sealed.</summary>
    public void Listen(CommandQueue queue)
    {
        Sim.Displays.Listen(queue);
        Sim.Knobs.Listen(queue);
    }

    /// <summary>Delivers the updates of a step, in the order they came.</summary>
    public void Publish()
    {
        foreach (ShipUpdate update in _updates)
        {
            switch (update.Kind)
            {
                case UpdateKind.Knob:
                    Client.Knobs.Of(update.Ship)[update.Place].Set((int)update.Value);
                    break;
                case UpdateKind.Gauge:
                    Client.Gauges.Of(update.Ship)[update.Place].Set(update.Value);
                    break;
                case UpdateKind.Page:
                    Client.Displays.Of(update.Ship)[update.Place].Show(update.Page);
                    break;
                case UpdateKind.Scroll:
                    Client.Displays.Of(update.Ship)[update.Place].Scroll(update.Page!, update.List!, (float)update.Value);
                    break;
            }
        }
        _updates.Clear();
    }
}
