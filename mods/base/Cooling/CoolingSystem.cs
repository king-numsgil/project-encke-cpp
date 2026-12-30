using Encke.Base.Ports;
using Encke.Base.Power;

namespace Encke.Base.Cooling;

/// <summary>
/// The cooling of one ship: two loops of lithium that take the torch's heat, and that of
/// whatever else has a port here, to the hull, which radiates it. It reads the ship's
/// knobs, sets its gauges, and turns a pump off itself when it trips.
/// </summary>
/// <remarks>
/// <para>
/// To start, with the banks on: each loop to HEAT until its lithium has melted, then its
/// pumps. A pump on frozen lithium trips. The heaters hold what they have melted, and
/// may as well stay on.
/// </para>
/// <para>
/// One pump on each loop is enough for the torch's cruise, and both for its boost. What
/// the loops cannot carry stays where it was made, which trips once it holds too much. What
/// they do carry heats the hull until that radiates as much, so the hull takes its time.
/// </para>
/// <para>
/// The loops are pressurized, to 20 or 30 atmospheres, so the lithium never boils.
/// Figures are rough, chosen to feel right.
/// </para>
/// </remarks>
public sealed class CoolingSystem
{
    // How fast the lithium follows the hull's heat, in seconds to all but 1/e.
    private const double MixSeconds = 2;

    private sealed class Loop
    {
        public Knob Heater = null!;
        public double Lithium;
        public double Hull;
        public double Carries;
        public double Most;
        public int Running;
    }

    private sealed class Pump
    {
        public Knob Knob = null!;
        public bool Runs;
        public bool Tripped;
        public double Draw;
    }

    // Something that makes heat, and what it holds of that, in joules.
    private sealed class Port(string name, HeatPortFile file)
    {
        public string Name { get; } = name;
        public HeatGauges Gauges { get; } = new(name);
        public double MostHeld { get; } = file.MostHeld;
        public double Makes;
        public double Held;
        public bool Tripped;
    }

    private readonly CoolingFile _file;
    private readonly Loop[] _loops;
    private readonly Pump[] _pumps;
    private readonly Port[] _ports;

    // Whether it has its knobs, which the first tick finds.
    private bool _found;
    private Knob _reset = null!;

    /// <summary>A cold one, as the game begins.</summary>
    /// <param name="file">What it is like, checked by <see cref="Check"/>.</param>
    /// <param name="ports">What puts its heat into it, by name.</param>
    public CoolingSystem(CoolingFile file, IEnumerable<KeyValuePair<string, HeatPortFile>> ports)
    {
        _file = file;
        _ports = [.. ports.Select(p => new Port(p.Key, p.Value))];
        _loops = [.. CoolingNames.Heater.Select(_ => new Loop { Lithium = file.Lithium.Cold, Hull = file.Lithium.Cold })];
        _pumps = [.. CoolingNames.Pump.Select(_ => new Pump())];
    }

    /// <summary>What a save has of it: all that a tick starts from and does not work out again.</summary>
    /// <param name="Loops">Each loop.</param>
    /// <param name="PumpsTripped">Whether each pump has.</param>
    /// <param name="Ports">What makes heat, by its name.</param>
    public sealed record State([FixedCount] LoopState[] Loops, [FixedCount] bool[] PumpsTripped, Dictionary<string, PortState> Ports);

    /// <summary>A loop in a <see cref="State"/>.</summary>
    /// <param name="Lithium">In kelvin.</param>
    /// <param name="Hull">Its half of the hull, in kelvin.</param>
    public sealed record LoopState(double Lithium, double Hull);

    /// <summary>A heat port in a <see cref="State"/>.</summary>
    /// <param name="Held">The heat it could not get rid of, in joules.</param>
    /// <param name="Tripped">Whether that was too much.</param>
    public sealed record PortState(double Held, bool Tripped);

    /// <summary>How it is now, for a save.</summary>
    public State Save() => new(
        [.. _loops.Select(l => new LoopState(l.Lithium, l.Hull))], [.. _pumps.Select(p => p.Tripped)],
        _ports.ToDictionary(p => p.Name, p => new PortState(p.Held, p.Tripped)));

    /// <summary>Goes on from a save.</summary>
    /// <param name="state">With the loops, pumps and ports that <see cref="Save"/> gives.</param>
    public void Restore(State state)
    {
        for (int i = 0; i < _loops.Length; ++i)
        {
            (_loops[i].Lithium, _loops[i].Hull) = state.Loops[i];
        }
        for (int i = 0; i < _pumps.Length; ++i)
        {
            _pumps[i].Tripped = state.PumpsTripped[i];
        }
        foreach (Port port in _ports)
        {
            if (state.Ports.TryGetValue(port.Name, out PortState? saved))
            {
                (port.Held, port.Tripped) = saved;
            }
        }
    }

    /// <summary>Adds what the heaters and the pumps draw by, a port on each bus.</summary>
    /// <param name="ports">The ship's.</param>
    public static void AddPorts(ShipPorts ports)
    {
        ports.Power.Add("cooling_a", new PowerPortFile(PowerBus.A));
        ports.Power.Add("cooling_b", new PowerPortFile(PowerBus.B));
    }

    /// <summary>Whether a ship's file makes sense: the numbers, and the knobs it has to have.</summary>
    /// <param name="file">Its cooling.</param>
    /// <param name="power">Its power, or null for none.</param>
    /// <param name="knobs">All of its knobs.</param>
    /// <exception cref="InvalidDataException">It does not.</exception>
    public static void Check(CoolingFile file, PowerFile? power, IReadOnlyList<KnobPlan> knobs)
    {
        if (power is null)
        {
            throw new InvalidDataException("its cooling needs power, and it has none");
        }
        (LithiumFile lithium, PumpsFile pumps, HullFile hull) = file;
        void Require(bool fine, string what)
        {
            if (!fine)
            {
                throw new InvalidDataException($"its cooling makes no sense: {what}");
            }
        }
        Require(lithium.Cold > 0 && lithium.Cold < lithium.Melts && lithium.Melts < lithium.Hot, "the lithium's cold, melts and hot must rise in that order");
        Require(lithium.Heater > 0 && lithium.HeatCapacity > 0 && lithium.CoolSeconds > 0, "the lithium's heater, heat_capacity and cool_seconds must be over 0");
        Require(pumps.One > 0 && pumps.Two >= pumps.One, "one pump must carry something, and two no less");
        Require(pumps.LeastPower >= 0 && pumps.MostPower >= pumps.LeastPower, "the pumps' least_power and most_power must rise in that order");
        Require(hull.HeatCapacity > 0 && hull.Radiates > 0, "the hull's heat_capacity and radiates must be over 0");
        Require(hull.Limit > lithium.Cold && hull.Danger > hull.Limit, "the hull's danger must be over its limit");

        foreach ((string name, string[] positions) in CoolingNames.Knobs)
        {
            Require(knobs.FirstOrDefault(k => k.Name == name)?.Positions.SequenceEqual(positions) == true,
                $"it needs a knob \"{name}\" with the positions {string.Join(", ", positions)}");
        }
    }

    private void Find(SimShip ship)
    {
        // There, or Check would have stopped the game.
        _reset = ship.Knob(CoolingNames.Reset)!;
        for (int i = 0; i < _loops.Length; ++i)
        {
            _loops[i].Heater = ship.Knob(CoolingNames.Heater[i])!;
        }
        for (int i = 0; i < _pumps.Length; ++i)
        {
            _pumps[i].Knob = ship.Knob(CoolingNames.Pump[i])!;
        }
    }

    private static bool Live(SimShip ship, int bus) => ship.Gauge(CoolingNames.PowerPort[bus].Feed)!.Value > 0;

    /// <summary>Goes on by a tick of the <see cref="SystemClock"/>, after the ship's <see cref="PowerSystem"/>.</summary>
    /// <param name="ship">The same ship every time, one with power.</param>
    /// <param name="seconds">How long the tick is.</param>
    public void Tick(SimShip ship, double seconds)
    {
        if (!_found)
        {
            Find(ship);
            _found = true;
        }
        if (_reset.IsOn)
        {
            foreach (Pump pump in _pumps)
            {
                pump.Tripped = false;
            }
            foreach (Port port in _ports)
            {
                port.Tripped = false;
            }
            ship.Turn(_reset, "OFF");
        }

        RunPumps(ship);
        CarryHeat(ship, seconds);
        Span<double> draw = stackalloc double[PowerNames.Buses];
        for (int i = 0; i < _loops.Length; ++i)
        {
            draw[i] += Heat(_loops[i], Live(ship, i), seconds);
            Radiate(_loops[i], seconds);
        }
        for (int i = 0; i < _pumps.Length; ++i)
        {
            draw[i % PowerNames.Buses] += _pumps[i].Draw;
        }
        for (int i = 0; i < draw.Length; ++i)
        {
            ship.SetGauge(CoolingNames.PowerPort[i].Draw, draw[i]);
        }
        SetGauges(ship);
    }

    // Which run, and what each loop can carry on those.
    private void RunPumps(SimShip ship)
    {
        foreach (Loop loop in _loops)
        {
            loop.Running = 0;
        }
        for (int i = 0; i < _pumps.Length; ++i)
        {
            Pump pump = _pumps[i];
            Loop loop = _loops[i / CoolingNames.PumpsPerLoop];
            bool turns = pump.Knob.IsOn && Live(ship, i % PowerNames.Buses);
            pump.Tripped |= turns && loop.Lithium < _file.Lithium.Melts;
            if (pump.Tripped)
            {
                ship.Turn(pump.Knob, "OFF");
            }
            pump.Runs = turns && !pump.Tripped;
            loop.Running += pump.Runs ? 1 : 0;
        }
        foreach (Loop loop in _loops)
        {
            loop.Most = loop.Running switch
            {
                0 => 0,
                1 => _file.Pumps.One,
                _ => _file.Pumps.Two,
            };
        }
    }

    // The heat of every port into the loops, as evenly as those can take it, with what is
    // left staying where it was made.
    private void CarryHeat(SimShip ship, double seconds)
    {
        double held = 0;
        foreach (Port port in _ports)
        {
            port.Makes = Math.Max(0, ship.Gauge(port.Gauges.Makes)!.Value);
            port.Held += port.Makes * seconds;
            held += port.Held;
        }

        double asked = held / seconds;
        double first = Math.Min(asked / 2, _loops[0].Most);
        _loops[1].Carries = Math.Min(asked - first, _loops[1].Most);
        _loops[0].Carries = Math.Min(asked - _loops[1].Carries, _loops[0].Most);
        double carried = (_loops[0].Carries + _loops[1].Carries) * seconds;
        foreach (Port port in _ports)
        {
            // Each is rid of its part of what they hold together.
            port.Held = Math.Max(0, port.Held - (held > 0 ? port.Held / held * carried : 0));
            if (port.Held >= port.MostHeld)
            {
                port.Held = port.MostHeld;
                port.Tripped = true;
            }
        }

        // A pump works harder with the square of what it moves.
        PumpsFile pumps = _file.Pumps;
        for (int i = 0; i < _pumps.Length; ++i)
        {
            Loop loop = _loops[i / CoolingNames.PumpsPerLoop];
            double share = _pumps[i].Runs ? loop.Carries / loop.Running / pumps.One : 0;
            _pumps[i].Draw = _pumps[i].Runs ? Math.Clamp(pumps.MostPower * share * share, pumps.LeastPower, pumps.MostPower) : 0;
        }
    }

    // The lithium: its heater, what it loses, and what it takes from the hull. Returns
    // what the heater draws.
    private double Heat(Loop loop, bool live, double seconds)
    {
        LithiumFile file = _file.Lithium;
        double loses = file.HeatCapacity * (loop.Lithium - file.Cold) / file.CoolSeconds;
        double draw = 0;
        if (live && loop.Heater.IsOn)
        {
            draw = Math.Clamp(loses + file.HeatCapacity * (file.Hot - loop.Lithium) / seconds, 0, file.Heater);
        }
        loop.Lithium += (draw - loses) * seconds / file.HeatCapacity;

        // It is as hot as the hull, flowing or not, since the pipes run through the skin.
        // A cold hull does not freeze it: the pipes there are heated too.
        double hull = Math.Max(loop.Hull, Math.Min(loop.Lithium, file.Hot));
        loop.Lithium += (hull - loop.Lithium) * (1 - Math.Exp(-seconds / MixSeconds));
        return draw;
    }

    // A loop's half of the hull: what comes in, against what it gives off.
    private void Radiate(Loop loop, double seconds)
    {
        HullFile hull = _file.Hull;
        double share = loop.Hull / hull.Limit;
        double floor = _file.Lithium.Cold / hull.Limit;
        double gives = hull.Radiates / 2 * (share * share * share * share - floor * floor * floor * floor);
        loop.Hull += (loop.Carries - gives) * seconds / (hull.HeatCapacity / 2);
    }

    private void SetGauges(SimShip ship)
    {
        double most = 0;
        for (int i = 0; i < _loops.Length; ++i)
        {
            Loop loop = _loops[i];
            most += loop.Most;
            ship.SetGauge(CoolingNames.Lithium[i], loop.Lithium);
            ship.SetGauge(CoolingNames.Molten[i], loop.Lithium >= _file.Lithium.Melts ? 1 : 0);
            ship.SetGauge(CoolingNames.Carries[i], loop.Carries);
            ship.SetGauge(CoolingNames.Most[i], loop.Most);
            ship.SetGauge(CoolingNames.Hull[i], loop.Hull);
        }
        for (int i = 0; i < _pumps.Length; ++i)
        {
            ship.SetGauge(CoolingNames.PumpDraw[i], _pumps[i].Draw);
            ship.SetGauge(CoolingNames.PumpTrip[i], _pumps[i].Tripped ? 1 : 0);
        }
        ship.SetGauge(CoolingNames.HullLimit, _file.Hull.Limit);
        ship.SetGauge(CoolingNames.HullDanger, _file.Hull.Danger);
        foreach (Port port in _ports)
        {
            double others = 0;
            foreach (Port other in _ports)
            {
                others += other == port ? 0 : other.Makes;
            }
            ship.SetGauge(port.Gauges.Cooled, Math.Max(0, most - others));
            ship.SetGauge(port.Gauges.Held, port.Held / port.MostHeld);
            ship.SetGauge(port.Gauges.Trip, port.Tripped ? 1 : 0);
        }
    }
}
