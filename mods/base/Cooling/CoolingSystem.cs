using Encke.Base.Power;

namespace Encke.Base.Cooling;

/// <summary>
/// The cooling of one ship: two loops of lithium that take the torch's heat to the hull,
/// which radiates it. It reads the ship's knobs, sets its gauges, and turns a pump off
/// itself when it trips.
/// </summary>
/// <remarks>
/// <para>
/// To start, with the banks on: each loop to HEAT until its lithium has melted, then its
/// pumps. A pump on frozen lithium trips. The heaters hold what they have melted, and
/// may as well stay on.
/// </para>
/// <para>
/// One pump on each loop is enough for the torch's cruise, and both for its boost. What
/// the loops cannot carry stays in the torch, which trips once it holds too much. What
/// they do carry heats the hull until that radiates as much, so the hull takes its time.
/// </para>
/// <para>
/// The loops are pressurized, to 20 or 30 atmospheres, so the lithium never boils.
/// Figures are rough, chosen to feel right.
/// </para>
/// </remarks>
public sealed class CoolingSystem
{
    // How fast lithium that flows takes the hull's heat, in seconds to all but 1/e.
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

    private readonly CoolingFile _file;
    private readonly Loop[] _loops;
    private readonly Pump[] _pumps;

    // What the torch holds, in joules.
    private double _held;
    private bool _torchTripped;

    private Knob _reset = null!;
    private SystemTicks? _ticks;

    /// <summary>A cold one, as the game begins.</summary>
    /// <param name="file">What it is like, checked by <see cref="Check"/>.</param>
    public CoolingSystem(CoolingFile file)
    {
        _file = file;
        _loops = [.. CoolingNames.Heater.Select(_ => new Loop { Lithium = file.Lithium.Cold, Hull = file.Lithium.Cold })];
        _pumps = [.. CoolingNames.Pump.Select(_ => new Pump())];
    }

    /// <summary>Whether a ship's file makes sense: the numbers, and the knobs it has to have.</summary>
    /// <param name="file">Its cooling.</param>
    /// <param name="knobs">All of its knobs.</param>
    /// <exception cref="InvalidDataException">It does not.</exception>
    public static void Check(CoolingFile file, IReadOnlyList<KnobPlan> knobs)
    {
        (TorchHeatFile torch, LithiumFile lithium, PumpsFile pumps, HullFile hull) = file;
        void Require(bool fine, string what)
        {
            if (!fine)
            {
                throw new InvalidDataException($"its cooling makes no sense: {what}");
            }
        }
        Require(torch.Rate > 0 && torch.BoostRate >= torch.Rate, "the torch's rate must be over 0, and its boost_rate no less");
        Require(torch.PulseHeat > 0 && torch.SteadyHeat >= 0 && torch.MostHeld > 0,
            "the torch's pulse_heat and most_held must be over 0, and its steady_heat not under it");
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

    /// <summary>Goes on by a step, after the ship's <see cref="PowerSystem"/>. Most steps only wait for the next tick.</summary>
    /// <param name="ship">The same ship every time, one with power.</param>
    /// <param name="seconds">How long the step is.</param>
    public void Step(SimShip ship, double seconds)
    {
        _ticks ??= new SystemTicks(Find(ship));
        if (_ticks.Step() is not 0 and var steps)
        {
            Tick(ship, steps * seconds);
            _ticks.Done();
        }
    }

    // Returns every knob.
    private Knob[] Find(SimShip ship)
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
        return [_reset, .. _loops.Select(l => l.Heater), .. _pumps.Select(p => p.Knob)];
    }

    private static bool Live(SimShip ship, int bus) => ship.Gauge(PowerNames.BusSupply[bus])!.Value > 0;

    private void Tick(SimShip ship, double seconds)
    {
        if (_reset.IsOn)
        {
            foreach (Pump pump in _pumps)
            {
                pump.Tripped = false;
            }
            _torchTripped = false;
            ship.Turn(_reset, "OFF");
        }

        RunPumps(ship);
        double rate = CarryHeat(ship, seconds);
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
            ship.SetGauge(PowerNames.BusCooling[i], draw[i]);
        }
        SetGauges(ship, rate);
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

    // The torch's heat into the loops, as evenly as they can take it, with what is left
    // staying in the torch. Returns the torch's pulses a second.
    private double CarryHeat(SimShip ship, double seconds)
    {
        TorchHeatFile torch = _file.Torch;
        bool burns = ship.Gauge(PowerNames.TorchLit)!.Value > 0;
        double rate = ship.Gauge(PowerNames.TorchThrottle)!.Value * (ship.Gauge(PowerNames.TorchBoost)!.Value > 0 ? torch.BoostRate : torch.Rate);
        _held += (burns ? rate * torch.PulseHeat + torch.SteadyHeat : 0) * seconds;

        double asked = _held / seconds;
        double first = Math.Min(asked / 2, _loops[0].Most);
        _loops[1].Carries = Math.Min(asked - first, _loops[1].Most);
        _loops[0].Carries = Math.Min(asked - _loops[1].Carries, _loops[0].Most);
        _held = Math.Max(0, _held - (_loops[0].Carries + _loops[1].Carries) * seconds);
        if (_held >= torch.MostHeld)
        {
            _held = torch.MostHeld;
            _torchTripped = true;
        }

        // A pump works harder with the square of what it moves.
        PumpsFile pumps = _file.Pumps;
        for (int i = 0; i < _pumps.Length; ++i)
        {
            Loop loop = _loops[i / CoolingNames.PumpsPerLoop];
            double share = _pumps[i].Runs ? loop.Carries / loop.Running / pumps.One : 0;
            _pumps[i].Draw = _pumps[i].Runs ? Math.Clamp(pumps.MostPower * share * share, pumps.LeastPower, pumps.MostPower) : 0;
        }
        return rate;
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

        // Flowing, it is as hot as the hull. A cold hull does not freeze it: the pipes
        // there are heated too.
        if (loop.Running > 0)
        {
            double hull = Math.Max(loop.Hull, Math.Min(loop.Lithium, file.Hot));
            loop.Lithium += (hull - loop.Lithium) * (1 - Math.Exp(-seconds / MixSeconds));
        }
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

    private void SetGauges(SimShip ship, double rate)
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
        ship.SetGauge(CoolingNames.TorchRate, rate);
        ship.SetGauge(CoolingNames.CooledRate, Math.Max(0, (most - _file.Torch.SteadyHeat) / _file.Torch.PulseHeat));
        ship.SetGauge(CoolingNames.TorchHeat, _held / _file.Torch.MostHeld);
        ship.SetGauge(CoolingNames.TorchTrip, _torchTripped ? 1 : 0);
    }
}
