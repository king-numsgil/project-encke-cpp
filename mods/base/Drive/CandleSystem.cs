using Encke.Base.Flight;
using Encke.Base.Ports;
using Encke.Base.Power;

namespace Encke.Base.Drive;

/// <summary>
/// The four candles of one ship, small fusion engines around the torch to climb and land
/// on: their start, their thrust, and the neon that is both that and what cools them. It
/// reads the ship's knobs and the pilot's lever, and sets its gauges.
/// </summary>
/// <remarks>
/// <para>
/// To start, with a bank on their bus: the check of the magnets, each candle to HEAT, the
/// tail doors and the neon, and once a candle is hot, that to LIGHT. From there it feeds
/// itself and asks nothing of the ship but neon.
/// </para>
/// <para>
/// Until it is lit a candle takes no neon and pushes nothing, so it can be heated behind
/// shut doors, as on the way down through air. Back at HEAT it goes out and is kept hot.
/// </para>
/// <para>
/// A lit candle never burns lower than idle, so it always pushes a little and always
/// takes neon. The lever works those that are lit across from each other, since one alone
/// would push the ship to the side. The rest idle.
/// </para>
/// <para>
/// A mistake costs time: one that gets too hot goes out, and has to be started again.
/// Nothing but the torch's tap charges the banks, so heating stops while they can still
/// light that.
/// </para>
/// </remarks>
public sealed class CandleSystem
{
    private const double StandardGravity = 9.80665;

    // Liquid neon, and the ship's insides, in kelvin.
    private const double NeonKelvin = 27;
    private const double ShipKelvin = 291;

    private sealed class Candle
    {
        public Knob Knob = null!;
        public CandleStage Stage;
        public CandleHold Hold;
        public double Density;

        // How far what holds it has come down since it was hot, 0 to 1.
        public double Settled;
        public double Kelvin = ShipKelvin;
        public bool Tripped;
    }

    private readonly CandlesFile _file;
    private readonly double _bankFloor;
    private readonly Candle[] _candles = [.. CandleNames.Candle.Select(_ => new Candle())];

    // 0 to 1.
    private double _doors;
    private double _field;

    // The neon since the game began, in kilograms, and the push over the last step, in
    // newtons.
    private double _used;
    private double _thrust;

    // Whether it has its knobs and gauges, which the first step or tick finds.
    private bool _found;
    private Gauge _mass = null!;
    private Gauge _left = null!;
    private Gauge _feed = null!;
    private Knob _lever = null!;
    private Knob _doorsKnob = null!;
    private Knob _neon = null!;
    private Knob _flow = null!;
    private Knob _fieldKnob = null!;
    private double[] _flows = [];

    /// <summary>Cold ones, as the game begins.</summary>
    /// <param name="file">What they are like, checked by <see cref="Check"/>.</param>
    /// <param name="bankFloor">What heating them leaves in every bank behind their bus, in joules, so that the torch can be lit again.</param>
    public CandleSystem(CandlesFile file, double bankFloor)
    {
        _file = file;
        _bankFloor = bankFloor;
    }

    /// <summary>What a save has of them. Those that were lit still are, and the lever takes them from there.</summary>
    /// <param name="Doors">How far the tail doors are open, 0 to 1.</param>
    /// <param name="Field">How far the check of the magnets is, 0 to 1.</param>
    /// <param name="NeonUsed">Since the game began, in kilograms.</param>
    /// <param name="Thrust">Over the last step, in newtons, for the gauges.</param>
    /// <param name="Candles">Each of them.</param>
    public sealed record State(double Doors, double Field, double NeonUsed, double Thrust, [FixedCount] CandleState[] Candles);

    /// <summary>A candle in a <see cref="State"/>.</summary>
    /// <param name="Stage">How far its start is.</param>
    /// <param name="Density">Of its plasma, 0 to 1.</param>
    /// <param name="Settled">How far what holds that has come down, 0 to 1.</param>
    /// <param name="Kelvin">How hot its structure is.</param>
    /// <param name="Tripped">Whether that was too hot.</param>
    public sealed record CandleState(CandleStage Stage, double Density, double Settled, double Kelvin, bool Tripped);

    /// <summary>How they are now, for a save.</summary>
    public State Save() => new(
        _doors, _field, _used, _thrust, [.. _candles.Select(c => new CandleState(c.Stage, c.Density, c.Settled, c.Kelvin, c.Tripped))]);

    /// <summary>Goes on from a save.</summary>
    /// <param name="state">With as many candles as <see cref="Save"/> gives.</param>
    public void Restore(State state)
    {
        (_doors, _field, _used, _thrust, CandleState[] candles) = state;
        for (int i = 0; i < _candles.Length; ++i)
        {
            Candle candle = _candles[i];
            (candle.Stage, candle.Density, candle.Settled, candle.Kelvin, candle.Tripped) = candles[i];
        }
    }

    /// <summary>Whether a ship's files make sense: the numbers, and the ports and knobs it has to have.</summary>
    /// <param name="file">Its candles.</param>
    /// <param name="ports">All of its ports.</param>
    /// <param name="knobs">All of its knobs.</param>
    /// <exception cref="InvalidDataException">They do not.</exception>
    public static void Check(CandlesFile file, ShipPorts ports, IReadOnlyList<KnobPlan> knobs)
    {
        void Require(bool fine, string what)
        {
            if (!fine)
            {
                throw new InvalidDataException($"its candles make no sense: {what}");
            }
        }
        Require(ports.Power.ContainsKey("candle"), "they need a port \"candle\" for power");
        Require(ports.Propellant.GetValueOrDefault("candle_neon") is { Tank: Tank.Neon }, "they need a propellant port \"candle_neon\" from the neon tank");
        Require(file.JetPower > 0 && file.FullFlow > 0, "their jet_power and full_flow must be over 0");
        Require(file.Idle is > 0 and < 1, "their idle must be between 0 and 1");
        Require(file.HeaterPower >= 0 && file.FillEnergy >= 0, "their heater_power and fill_energy cannot be under 0");
        Require(file.HoldShare is >= 0 and <= 1, "their hold_share must be 0 to 1");
        Require(file.ThrottleSeconds > 0 && file.HeatSeconds > 0 && file.SettleSeconds > 0 && file.DoorSeconds > 0 && file.FieldSeconds > 0,
            "their times must be over 0");
        CandleHeatFile heat = file.Heat;
        Require(heat.ByDensity >= 0 && heat.BySquare >= 0 && heat.NeonTakes > 0 && heat.HeatCapacity > 0 && heat.CoolSeconds > 0,
            "their heat needs a neon_takes, a heat_capacity and a cool_seconds over 0, and no heat under it");
        Require(heat.Hold > ShipKelvin && heat.Trip > heat.Hold, $"their heat's trip must be over its hold, and that over {ShipKelvin}");

        foreach ((string name, string[] positions) in CandleNames.Knobs)
        {
            Require(knobs.FirstOrDefault(k => k.Name == name)?.Positions.SequenceEqual(positions) == true,
                $"they need a knob \"{name}\" with the positions {string.Join(", ", positions)}");
        }
        Require(knobs.FirstOrDefault(k => k.Name == CandleNames.Flow)?.Positions.All(p => TorchSystem.Number(p) is >= 0) == true,
            $"they need a knob \"{CandleNames.Flow}\" whose positions are numbers, none under 0");
    }

    /// <summary>
    /// Answers the lever and moves the tail doors, every step, and after <see cref="Tick"/>
    /// in one that has a tick. All else about them goes by the ticks.
    /// </summary>
    /// <param name="ship">The same ship every time, one with power.</param>
    /// <param name="controls">What the pilot asks: centred while nothing carries it to the candles.</param>
    /// <param name="seconds">How long the step is.</param>
    /// <returns>What they push with over this step, in newtons, toward the bow.</returns>
    public double Step(SimShip ship, in FlightControls controls, double seconds)
    {
        Find(ship);
        MoveDoors(ship, seconds);
        double lever =_lever.IsOn ? Math.Clamp(controls.Thrust, 0, 1) : 0;
        double most = (1 - _file.Idle) * seconds / _file.ThrottleSeconds;
        _thrust = 0;
        for (int i = 0; i < _candles.Length; ++i)
        {
            Candle candle = _candles[i];
            if (candle.Stage != CandleStage.Lit)
            {
                ship.SetGauge(CandleNames.Plume[i], 0);
                continue;
            }
            double wanted = _file.Idle + (Paired(i) ? lever : 0) * (1 - _file.Idle);
            candle.Density += Math.Clamp(wanted - candle.Density, -most, most);
            // The neon answers at once, where the plasma takes its time.
            double flow = FlowAt(candle.Density);
            _used += flow / _candles.Length * seconds;
            _thrust += _file.Thrust(candle.Density, flow) / _candles.Length;
            ship.SetGauge(CandleNames.Plume[i], candle.Density);
        }
        ship.SetGauge(CandleNames.NeonPort.Used, _used);
        return _thrust;
    }

    // Its knobs, and the gauges it reads most, the first time.
    private void Find(SimShip ship)
    {
        if (_found)
        {
            return;
        }
        _found = true;

        // There, or Check would have stopped the game.
        Knob Named(string name) => ship.Knob(name)!;
        _lever = Named(CandleNames.Lever);
        _doorsKnob = Named(CandleNames.Doors);
        _neon = Named(CandleNames.Neon);
        _flow = Named(CandleNames.Flow);
        _fieldKnob = Named(CandleNames.Field);
        _flows = [.. _flow.Positions.Select(p => TorchSystem.Number(p)!.Value)];
        for (int i = 0; i < _candles.Length; ++i)
        {
            _candles[i].Knob = Named(CandleNames.Candle[i]);
        }
        _mass = ship.Gauge(TankNames.ShipMass)!;
        _left = ship.Gauge(CandleNames.NeonPort.Left)!;
        _feed = ship.Gauge(CandleNames.PowerPort.Feed)!;
    }

    private static double Read(SimShip ship, string gauge) => ship.Gauge(gauge)?.Value ?? 0;

    // Whether it and the one across from it are both lit.
    private bool Paired(int candle) =>
        _candles[candle].Stage == CandleStage.Lit && _candles[(candle + CandleNames.Count / 2) % CandleNames.Count].Stage == CandleStage.Lit;

    // The neon at some density, in kilograms a second, as if all four were lit and at it.
    private double FlowAt(double density) => _left.Value <= 0 ? 0 : _neon.Position switch
    {
        "AUTO" => _file.AutoFlow(density),
        "MANUAL" => _flows[_flow.Index],
        _ => 0,
    };

    /// <summary>
    /// Goes on by a tick of the <see cref="SystemClock"/>, after the ship's
    /// <see cref="ShipTanks"/> and its <see cref="PowerSystem"/>: the magnets, and each
    /// candle's start and heat.
    /// </summary>
    /// <param name="ship">The same ship every time, one with power.</param>
    /// <param name="seconds">How long the tick is.</param>
    public void Tick(SimShip ship, double seconds)
    {
        Find(ship);
        bool powered = _feed.Value > 0;
        // Only the check takes power. What it found holds until the magnets are let go.
        _field = !_fieldKnob.IsOn ? 0 : powered ? Whole(_field + seconds / _file.FieldSeconds) : _field;

        double draw = 0;
        foreach (Candle candle in _candles)
        {
            Start(ship, candle, powered, seconds);
            Warm(ship, candle, seconds);
            draw += candle.Stage switch
            {
                CandleStage.Heating => _file.HeaterPower * candle.Density + _file.FillEnergy / _file.HeatSeconds,
                CandleStage.Hot => _file.HoldPower(candle.Settled),
                _ => 0,
            };
        }
        ship.SetGauge(CandleNames.PowerPort.Draw, draw / _candles.Length);
        SetGauges(ship);
    }

    // Tenths do not add up to quite 1.
    private static double Whole(double share) => share > 1 - 1e-9 ? 1 : share;

    // They stay open under a candle that burns: the switch springs back. Every step, since
    // they are seen to move.
    private void MoveDoors(SimShip ship, double seconds)
    {
        foreach (Candle candle in _candles)
        {
            if (candle.Stage == CandleStage.Lit && candle.Knob.Position == "LIGHT" && !_doorsKnob.IsOn)
            {
                ship.Turn(_doorsKnob, "OPEN");
            }
        }
        if (_feed.Value > 0)
        {
            _doors = Whole(Math.Max(0, _doors + (_doorsKnob.IsOn ? seconds : -seconds) / _file.DoorSeconds));
        }
        ship.SetGauge(CandleNames.DoorsOpen, _doors);
    }

    // What is in the way of having plasma in one. A lit one needs only its magnets: without
    // neon it goes on until it is too hot. The banks are looked at one by one, since the
    // torch wants three that can each give their part.
    private CandleHold WhyNoPlasma(SimShip ship, Candle candle, bool powered) =>
        candle.Tripped ? CandleHold.Overheat
        : candle.Stage == CandleStage.Lit ? _field < 1 ? CandleHold.Field : CandleHold.None
        : !powered ? CandleHold.Power
        : Read(ship, CandleNames.PowerPort.Emptiest) <= _bankFloor ? CandleHold.Banks
        : _field < 1 ? CandleHold.Field
        : CandleHold.None;

    // And of lighting that, in the order of the panel.
    private CandleHold WhyNoFire() =>
        _doors < 1 ? CandleHold.Doors
        : !_neon.IsOn ? CandleHold.Neon
        : _left.Value <= 0 ? CandleHold.Empty
        : CandleHold.None;

    // Its knob, against all that it needs.
    private void Start(SimShip ship, Candle candle, bool powered, double seconds)
    {
        candle.Tripped &= !candle.Knob.IsOn;
        if (!candle.Knob.IsOn)
        {
            PutOut(candle);
            candle.Hold = WhyNoPlasma(ship, candle, powered);
            return;
        }
        if (candle.Stage == CandleStage.Lit && candle.Knob.Position != "LIGHT")
        {
            // Out, but kept hot. Its plasma was steady already, so that takes little.
            candle.Stage = CandleStage.Hot;
            candle.Settled = 1;
        }
        candle.Hold = WhyNoPlasma(ship, candle, powered);
        if (candle.Hold != CandleHold.None && (candle.Stage == CandleStage.Lit || candle.Hold == CandleHold.Banks))
        {
            // Off, or it would start again by itself, on the banks.
            PutOut(candle);
            ship.Turn(candle.Knob, "OFF");
            return;
        }
        if (candle.Stage == CandleStage.Lit)
        {
            return;
        }
        if (candle.Hold != CandleHold.None)
        {
            PutOut(candle);
        }
        else
        {
            candle.Settled = candle.Stage == CandleStage.Hot ? Whole(candle.Settled + seconds / _file.SettleSeconds) : 0;
            candle.Density = Math.Min(candle.Density + _file.Idle * seconds / _file.HeatSeconds, _file.Idle);
            // A hair's grace, for what adding them up leaves over.
            candle.Stage = candle.Density > _file.Idle * (1 - 1e-9) ? CandleStage.Hot : CandleStage.Heating;
        }
        if (candle.Knob.Position == "LIGHT")
        {
            if (candle.Stage == CandleStage.Hot && WhyNoFire() == CandleHold.None)
            {
                candle.Stage = CandleStage.Lit;
            }
            else
            {
                // Too soon, and refused.
                ship.Turn(candle.Knob, "HEAT");
            }
        }
        if (candle.Stage == CandleStage.Hot)
        {
            candle.Hold = WhyNoFire();
        }
    }

    private static void PutOut(Candle candle)
    {
        candle.Stage = CandleStage.Out;
        candle.Density = 0;
    }

    // Its structure: what the burning plasma puts in, against what the neon takes. One that
    // is not lit only cools, slowly: what its heaters leave in it is not counted.
    private void Warm(SimShip ship, Candle candle, double seconds)
    {
        CandleHeatFile heat = _file.Heat;
        if (candle.Stage != CandleStage.Lit)
        {
            candle.Kelvin += (ShipKelvin - candle.Kelvin) * (1 - Math.Exp(-seconds / heat.CoolSeconds));
            return;
        }
        double takes = FlowAt(candle.Density) * heat.NeonTakes * (candle.Kelvin - NeonKelvin) / (heat.Hold - NeonKelvin);
        candle.Kelvin += (heat.At(candle.Density) - takes) * seconds / heat.HeatCapacity;
        if (candle.Kelvin >= heat.Trip)
        {
            PutOut(candle);
            candle.Tripped = true;
            candle.Hold = CandleHold.Overheat;
            ship.Turn(candle.Knob, "OFF");
        }
    }

    private void SetGauges(SimShip ship)
    {
        double flow = 0;
        int paired = 0;
        for (int i = 0; i < _candles.Length; ++i)
        {
            Candle candle = _candles[i];
            flow += candle.Stage == CandleStage.Lit ? FlowAt(candle.Density) / _candles.Length : 0;
            paired += Paired(i) ? 1 : 0;
            ship.SetGauge(CandleNames.Stage[i], (int)candle.Stage);
            ship.SetGauge(CandleNames.Hold[i], (int)candle.Hold);
            ship.SetGauge(CandleNames.Paired[i], Paired(i) ? 1 : 0);
            ship.SetGauge(CandleNames.Density[i], candle.Density);
            ship.SetGauge(CandleNames.Kelvin[i], candle.Kelvin);
        }
        double weight = _mass.Value * StandardGravity;
        double share = paired > 0 ? (double)paired / _candles.Length : 1;
        ship.SetGauge(CandleNames.FieldChecked, _field);
        ship.SetGauge(CandleNames.HoldKelvin, _file.Heat.Hold);
        ship.SetGauge(CandleNames.TripKelvin, _file.Heat.Trip);
        ship.SetGauge(CandleNames.FlowNow, flow);
        ship.SetGauge(CandleNames.PlumeNeon, flow > 0 ? 1 : 0);
        ship.SetGauge(CandleNames.ThrustG, _thrust / weight);
        ship.SetGauge(CandleNames.FullG, _file.Thrust(1, FlowAt(1)) * share / weight);
        ship.SetGauge(CandleNames.TankLasts, flow > 0 ? _left.Value / flow : 0);
        ship.SetGauge(CandleNames.ReserveLasts, flow > 0 ? Math.Min(_left.Value, Read(ship, TankNames.NeonReserve)) / flow : 0);
    }
}
