using System.Globalization;
using Encke.Base.Cooling;
using Encke.Base.Flight;
using Encke.Base.Power;

namespace Encke.Base.Drive;

/// <summary>
/// The torch of one ship: its start, what it burns, and the thrust that comes of it. It
/// reads the ship's knobs and the pilot's lever, and sets its gauges.
/// </summary>
/// <remarks>
/// <para>
/// To start, with three banks behind bus A and coolant flowing: the nozzle's field, the
/// pellet feed, the drivers to WARM, then IGNITE and the tap. From there the lever does
/// it: off zero it lights the torch, which the banks pay for, and back at zero the
/// pulses stop.
/// </para>
/// <para>
/// The lever is the pulse rate, and so the heat. Neon is thrust without heat, paid for
/// in neon. The torch leaves the candles what they land on.
/// </para>
/// <para>
/// A mistake costs time, but for one: to light it without a field takes an override
/// behind a guard, and wrecks the bell.
/// </para>
/// </remarks>
public sealed class TorchSystem
{
    private const double StandardGravity = 9.80665;

    private readonly TorchFile _file;
    private readonly ShipTanks _tanks;

    // 0 to 1.
    private double _field;
    private double _drivers;

    private TorchStage _stage;
    private TorchHold _hold;
    private double _lighting;
    private bool _wrecked;

    // It went out with the lever off zero, and waits for that to come back: or it would
    // light again and again, on the banks. And whether it was for want of the tap.
    private bool _waits;
    private bool _forTap;

    private double _rate;
    private double _ratio;

    // Since the last tick.
    private double _pulses;

    private bool _found;
    private Knob _fieldKnob = null!;
    private Knob _feed = null!;
    private Knob _driversKnob = null!;
    private Knob _ignite = null!;
    private Knob _tap = null!;
    private Knob _override = null!;
    private Knob _doping = null!;
    private Knob _dopingRatio = null!;
    private double[] _ratios = [];

    // Which engine the lever works, on a ship with candles too, or null.
    private Knob? _lever;

    /// <summary>A cold one, as the game begins.</summary>
    /// <param name="file">What it is like, checked by <see cref="Check"/>.</param>
    /// <param name="tanks">What it burns, whose file is checked likewise.</param>
    public TorchSystem(TorchFile file, ShipTanks tanks)
    {
        _file = file;
        _tanks = tanks;
    }

    /// <summary>Whether a ship's files make sense: the numbers, and the knobs it has to have.</summary>
    /// <param name="file">Its torch.</param>
    /// <param name="tanks">Its tanks, or null for none.</param>
    /// <param name="power">Its power, or null for none.</param>
    /// <param name="mass">The whole ship's, in kilograms.</param>
    /// <param name="knobs">All of its knobs.</param>
    /// <exception cref="InvalidDataException">They do not.</exception>
    public static void Check(TorchFile file, TanksFile? tanks, PowerFile? power, double mass, IReadOnlyList<KnobPlan> knobs)
    {
        void Require(bool fine, string what)
        {
            if (!fine)
            {
                throw new InvalidDataException($"its torch makes no sense: {what}");
            }
        }
        if (tanks is null || power is null)
        {
            throw new InvalidDataException("its torch needs power and tanks");
        }
        Require(file.Pellet > 0 && file.Exhaust > 0, "its pellet and exhaust must be over 0");
        Require(file.Rate > 0 && file.BoostRate >= file.Rate, "its rate must be over 0, and its boost_rate no less");
        Require(file.PulseEnergy > 0 && file.LightPulses > 0 && file.TapSpare >= 0, "its pulse_energy and light_pulses must be over 0, and its tap_spare not under it");
        Require(file.AutoG >= 0, "its auto_g cannot be under 0");
        Require(power.RelightReserve >= file.LightEnergy, "the power's relight_reserve must be enough to light it");
        foreach (WarmUpFile part in (WarmUpFile[])[file.Field, file.Drivers])
        {
            Require(part.Seconds > 0 && part.CoolSeconds > 0 && part.Power >= 0, "its field and its drivers need times over 0, and a power that is not under 0");
        }
        foreach (TankFile tank in (TankFile[])[tanks.Neon, tanks.Pellets])
        {
            Require(tank.Capacity > 0 && tank.Contents >= 0 && tank.Contents <= tank.Capacity && tank.Reserve >= 0 && tank.Reserve <= tank.Capacity,
                "a tank cannot hold its contents or its reserve");
        }
        Require(tanks.Neon.Contents + tanks.Pellets.Contents < mass, "what is in the tanks weighs more than the ship");

        foreach ((string name, string[] positions) in TorchNames.Knobs)
        {
            Require(knobs.FirstOrDefault(k => k.Name == name)?.Positions.SequenceEqual(positions) == true,
                $"it needs a knob \"{name}\" with the positions {string.Join(", ", positions)}");
        }
        Require(knobs.FirstOrDefault(k => k.Name == TorchNames.DopingRatio)?.Positions.All(p => Number(p) is >= 0) == true,
            $"it needs a knob \"{TorchNames.DopingRatio}\" whose positions are numbers, none under 0");
    }

    /// <summary>
    /// Answers the lever, every step, and after <see cref="Tick"/> in one that has a
    /// tick. All else about the torch goes by the ticks.
    /// </summary>
    /// <param name="ship">The same ship every time, one with power.</param>
    /// <param name="controls">What the pilot asks: centred while nothing carries it to the torch.</param>
    /// <param name="seconds">How long the step is.</param>
    /// <returns>What it gives over this step.</returns>
    public MainDrive Step(SimShip ship, in FlightControls controls, double seconds)
    {
        Find(ship);
        Answer(ship, in controls, seconds);
        _pulses += _rate * seconds;
        Tell(ship);
        double mass = _tanks.Mass;
        return new MainDrive(_file.Thrust(_rate, _ratio) / mass, mass);
    }

    // Its knobs, the first time.
    private void Find(SimShip ship)
    {
        if (_found)
        {
            return;
        }
        _found = true;

        // There, or Check would have stopped the game.
        Knob Named(string name) => ship.Knob(name)!;
        _fieldKnob = Named(TorchNames.Field);
        _feed = Named(TorchNames.Feed);
        _driversKnob = Named(TorchNames.Drivers);
        _ignite = Named(TorchNames.Ignite);
        _tap = Named(TorchNames.Tap);
        _override = Named(TorchNames.Override);
        _doping = Named(TorchNames.Doping);
        _dopingRatio = Named(TorchNames.DopingRatio);
        _ratios = [.. _dopingRatio.Positions.Select(p => Number(p)!.Value)];
        _lever = ship.Knob(CandleNames.Lever);
    }

    /// <summary>The number that a knob's position is named, or null for one that is not a number.</summary>
    internal static double? Number(string position) =>
        double.TryParse(position, NumberStyles.AllowDecimalPoint, CultureInfo.InvariantCulture, out double number) ? number : null;

    private static double Read(SimShip ship, string gauge) => ship.Gauge(gauge)?.Value ?? 0;

    // The lever, against all that the torch needs.
    private void Answer(SimShip ship, in FlightControls controls, double seconds)
    {
        bool asked = controls.Thrust > 0;
        _waits &= asked;
        _hold = FindHold(ship);
        if (!asked || _hold != TorchHold.None)
        {
            // Handed the lever while that is forward, it waits as well.
            if (asked && (_stage != TorchStage.Out || _hold == TorchHold.Candles))
            {
                _waits = true;
                _forTap = _hold == TorchHold.Tap;
            }
            _stage = TorchStage.Out;
        }
        else if (_stage == TorchStage.Out)
        {
            _stage = TorchStage.Lighting;
            _lighting = 0;
        }
        else if (_stage == TorchStage.Lighting)
        {
            // Half a step's grace, for what adding them up leaves over.
            _lighting += seconds;
            _stage = _lighting > _file.LightSeconds - seconds / 2 ? TorchStage.Lit : TorchStage.Lighting;
        }

        // Only the override lets it come this far.
        if (_stage == TorchStage.Lit && _field < 1)
        {
            _wrecked = true;
            _hold = TorchHold.Bell;
            _stage = TorchStage.Out;
        }
        _rate = _stage == TorchStage.Lit ? Math.Min(controls.Thrust, 1) * (controls.Boost ? _file.BoostRate : _file.Rate) : 0;
    }

    // In the order of the panel, more or less, so that what it says is what to do next.
    private TorchHold FindHold(SimShip ship)
    {
        double feed = Read(ship, PowerNames.TorchFeed);
        double banks = Read(ship, PowerNames.TorchBanks);
        TorchHold hold =
            _wrecked ? TorchHold.Bell
            : Read(ship, CoolingNames.TorchTrip) > 0 ? TorchHold.Overheat
            : feed <= 0 ? TorchHold.Power
            : _field < 1 && _override.Position != "OVERRIDE" ? TorchHold.Field
            : !_feed.IsOn ? TorchHold.Feed
            : _tanks.Pellets <= 0 ? TorchHold.Pellets
            : _drivers < 1 ? TorchHold.Drivers
            : !_ignite.IsOn ? TorchHold.Ignite
            : _lever is { IsOn: true } ? TorchHold.Candles
            : TorchHold.None;
        if (hold != TorchHold.None)
        {
            return hold;
        }
        if (_stage == TorchStage.Lit)
        {
            // Without the tap the banks drive it, for seconds, and down to what lights it
            // twice more: nothing else charges them.
            return !_tap.IsOn && (_rate * _file.PulseEnergy > feed || banks <= 2 * _file.LightEnergy) ? TorchHold.Tap : TorchHold.None;
        }
        if (_stage == TorchStage.Lighting)
        {
            return TorchHold.None;
        }
        // A ship without cooling has no such gauge, and a torch that stays cool.
        return _waits ? _forTap && !_tap.IsOn ? TorchHold.Tap : TorchHold.Lever
            : ship.Gauge(CoolingNames.CooledRate) is { Value: <= 0 } ? TorchHold.Coolant
            : feed < _file.DriverPower ? TorchHold.Banks
            : banks < _file.LightEnergy ? TorchHold.Charge
            : TorchHold.None;
    }

    /// <summary>
    /// Goes on by a tick of the <see cref="SystemClock"/>, after the ship's
    /// <see cref="PowerSystem"/>, its <see cref="CoolingSystem"/> and its
    /// <see cref="CandleSystem"/>: what it burned
    /// since the last, its field, its drivers and the neon.
    /// </summary>
    /// <param name="ship">The same ship every time, one with power.</param>
    /// <param name="seconds">How long the tick is.</param>
    public void Tick(SimShip ship, double seconds)
    {
        Find(ship);
        Burn();
        bool powered = Read(ship, PowerNames.TorchFeed) > 0;
        _field = Move(_field, powered && _fieldKnob.IsOn, _file.Field, seconds);
        _drivers = Move(_drivers, powered && _driversKnob.IsOn, _file.Drivers, seconds);
        _ratio = FindRatio();

        double rate = _rate > 0 ? _rate : _file.Rate;
        double flow = rate * _file.Pellet;
        ship.SetGauge(TorchNames.FieldUp, _field);
        ship.SetGauge(TorchNames.DriversWarm, _drivers);
        ship.SetGauge(TorchNames.Ratio, _ratio);
        ship.SetGauge(TorchNames.FullG, _file.Thrust(_file.Rate, _ratio) / _tanks.Mass / StandardGravity);
        ship.SetGauge(TorchNames.Lasts, Math.Min(_tanks.Pellets / flow, _ratio > 0 ? _tanks.NeonOverReserve / (flow * _ratio) : double.MaxValue));
        ship.SetGauge(TorchNames.Lights, Math.Floor(Read(ship, PowerNames.TorchBanks) / _file.LightEnergy));
        ship.SetGauge(TorchNames.ShipMass, _tanks.Mass);
        ship.SetGauge(TorchNames.Neon, _tanks.Neon);
        ship.SetGauge(TorchNames.NeonFull, _tanks.File.Neon.Capacity);
        ship.SetGauge(TorchNames.NeonReserve, _tanks.File.Neon.Reserve);
        ship.SetGauge(TorchNames.Pellets, _tanks.Pellets);
        ship.SetGauge(TorchNames.PelletsFull, _tanks.File.Pellets.Capacity);
        ship.SetGauge(PowerNames.TorchStart, _file.DriverPower);
    }

    // What the pulses since the last tick have burned.
    private void Burn()
    {
        double pellets = Math.Min(_pulses * _file.Pellet, _tanks.Pellets);
        _tanks.TakeNeon(Math.Min(pellets * _ratio, _tanks.NeonOverReserve));
        _tanks.TakePellets(pellets);
        _pulses = 0;
    }

    // AUTO goes by what the ship weighs now, and never over the last that can be set by hand.
    private double FindRatio() => _tanks.NeonOverReserve <= 0 ? 0 : _doping.Position switch
    {
        "AUTO" => Math.Min(_file.RatioFor(_file.AutoG * StandardGravity * _tanks.Mass), _ratios[^1]),
        "MANUAL" => _ratios[_dopingRatio.Index],
        _ => 0,
    };

    private static double Move(double from, bool on, WarmUpFile part, double seconds)
    {
        double to = Math.Clamp(from + (on ? seconds / part.Seconds : -seconds / part.CoolSeconds), 0, 1);
        // Tenths do not add up to quite 1.
        return to > 1 - 1e-9 ? 1 : to;
    }

    // What the other systems go by, each step, since the lever may move in any.
    private void Tell(SimShip ship)
    {
        bool powered = Read(ship, PowerNames.TorchFeed) > 0;
        double draw = (powered && _fieldKnob.IsOn ? _file.Field.Power : 0) + (powered && _driversKnob.IsOn ? _file.Drivers.Power : 0);
        draw += _stage == TorchStage.Lighting ? _file.DriverPower : _tap.IsOn ? 0 : _rate * _file.PulseEnergy;
        ship.SetGauge(PowerNames.TorchDraw, draw);
        ship.SetGauge(PowerNames.TorchTap, _tap.IsOn ? _rate * _file.TapSpare : 0);
        ship.SetGauge(PowerNames.TorchLit, _stage == TorchStage.Lit ? 1 : 0);
        ship.SetGauge(PowerNames.TorchRate, _rate);
        ship.SetGauge(TorchNames.Stage, (int)_stage);
        ship.SetGauge(TorchNames.Hold, (int)_hold);
    }
}
