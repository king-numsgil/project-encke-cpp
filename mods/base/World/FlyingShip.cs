using Encke.Base.Cooling;
using Encke.Base.Drive;
using Encke.Base.Flight;
using Encke.Base.Hull;
using Encke.Base.Power;
using Encke.Base.Shipbuilding;

namespace Encke.Base.World;

/// <summary>A ship that flies, as the rules have it: what is fitted to her, running.</summary>
public sealed class FlyingShip
{
    private readonly ShipTanks? _tanks;
    private readonly PowerSystem? _power;
    private readonly CoolingSystem? _cooling;
    private readonly CandleSystem? _candles;
    private readonly TorchSystem? _torch;
    private readonly Actuators _actuators;
    private bool _ticked;

    /// <summary>Her systems as the game begins, cold and dark.</summary>
    /// <param name="built">What she is made of, by a <see cref="Shipyard"/>.</param>
    public FlyingShip(BuiltShip built)
    {
        Limits = built.Limits ?? throw new ArgumentException("a ship without engines does not fly", nameof(built));
        _tanks = built.Tanks is null ? null : new ShipTanks(built.Tanks, built.Plan.Mass, built.Ports.Propellant);
        _power = built.Power is null ? null : new PowerSystem(built.Power, built.Ports.Power, built.RelightReserve);
        _cooling = built.Cooling is null ? null : new CoolingSystem(built.Cooling, built.Ports.Heat);
        _candles = built.Candles is null ? null : new CandleSystem(built.Candles, built.BankFloor);
        _torch = built.Torch is null ? null : new TorchSystem(built.Torch);
        _actuators = new Actuators(built.Actuators ?? []);
    }

    /// <summary>What her thrusters can do, and a main drive that is not simulated.</summary>
    public FlightLimits Limits { get; }

    /// <summary>Writes down how every system is.</summary>
    /// <param name="save">Where to.</param>
    /// <param name="ship">Which ship this is.</param>
    public void Save(SaveWriter save, ShipId ship)
    {
        void Write<T>(string name, T? state) where T : class
        {
            if (state is not null)
            {
                save.Write(ship, name, state);
            }
        }
        Write("tanks", _tanks?.Save());
        Write("power", _power?.Save());
        Write("cooling", _cooling?.Save());
        Write("candles", _candles?.Save());
        Write("torch", _torch?.Save());
    }

    /// <summary>
    /// Has every system go on from a save. What a system is before that is what it begins a
    /// game with, so that is what whatever the save lacks is taken from.
    /// </summary>
    /// <param name="ship">The ship as she was saved.</param>
    public void Restore(SavedShip ship)
    {
        _tanks?.Restore(ship.Read("tanks", _tanks.Save()));
        _power?.Restore(ship.Read("power", _power.Save()));
        _cooling?.Restore(ship.Read("cooling", _cooling.Save()));
        _candles?.Restore(ship.Read("candles", _candles.Save()));
        _torch?.Restore(ship.Read("torch", _torch.Save()));
        _actuators.Restore();
    }

    /// <summary>Goes on by a tick of the <see cref="SystemClock"/>: every system, in the order that they feed each other.</summary>
    /// <param name="ship">The same ship every time.</param>
    /// <param name="seconds">How long the tick is.</param>
    public void Tick(SimShip ship, double seconds)
    {
        _ticked = true;
        _tanks?.Tick(ship);
        _power?.Tick(ship, seconds);
        _cooling?.Tick(ship, seconds);
        _candles?.Tick(ship, seconds);
        _torch?.Tick(ship, seconds);
    }

    /// <summary>Has her engines answer the lever, and her parts move, every step, and after <see cref="Tick"/> in one that has a tick.</summary>
    /// <param name="ship">The same ship every time.</param>
    /// <param name="controls">What the pilot asks: centred while nothing carries it to the engines.</param>
    /// <param name="seconds">How long the step is.</param>
    /// <returns>What the torch and the candles give together, or null for a ship with neither, whose main drive is in <see cref="Limits"/>.</returns>
    public MainDrive? Step(SimShip ship, in FlightControls controls, double seconds)
    {
        if (!_ticked)
        {
            // She may appear between two ticks, and the engines go by what she weighs.
            _tanks?.Tell(ship);
        }
        _actuators.Step(ship, seconds);
        PilotControls.Step(ship, seconds);
        MainDrive? main = _torch?.Step(ship, in controls, seconds);
        if (_candles is null)
        {
            return main;
        }
        double newtons = _candles.Step(ship, in controls, seconds);
        double mass = _tanks!.Mass;
        return new MainDrive((main?.Acceleration ?? 0) + newtons / mass, mass);
    }
}
