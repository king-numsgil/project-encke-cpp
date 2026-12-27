using Encke.Base.Cooling;
using Encke.Base.Power;

namespace Encke.Base.Flight;

/// <summary>
/// Whether the main drive burns: what the power system has for it and whether the
/// cooling takes its heat away, against what the lever asks. It keeps nothing of its
/// own; that the torch is lit is a gauge, as everything else about it.
/// </summary>
/// <remarks>
/// Its own start, what each light costs and what it gives back are not here yet
/// (<c>docs/ship-systems.md</c>).
/// </remarks>
public static class Torch
{
    /// <summary>What the pilot's controls come to with the torch as it is.</summary>
    /// <remarks>
    /// To light it takes the drivers' whole draw at once, more than one side's banks
    /// give, and a coolant loop that flows. Burning, it feeds its own drivers, and any
    /// live feed will do; and with the coolant gone it burns on until its own heat trips
    /// it. The thrusters are not the torch's, and always answer.
    /// </remarks>
    /// <param name="ship">The ship. One without a power system has a torch that asks for nothing, and one without cooling a torch that stays cool.</param>
    /// <param name="controls">What is asked of it.</param>
    /// <returns>The same, without thrust ahead while the torch is out.</returns>
    public static FlightControls Limit(SimShip ship, in FlightControls controls)
    {
        if (ship.Gauge(PowerNames.TorchFeed) is not { } feed || ship.Gauge(PowerNames.TorchStart) is not { } start
            || ship.Gauge(PowerNames.TorchLit) is not { } lit)
        {
            return controls;
        }
        bool asked = controls.Thrust > 0;
        bool cooled = ship.Gauge(CoolingNames.CooledRate) is not { Value: <= 0 };
        bool tripped = ship.Gauge(CoolingNames.TorchTrip) is { Value: > 0 };
        bool burns = asked && !tripped && feed.Value > 0 && (lit.Value > 0 || (cooled && feed.Value >= start.Value));
        Tell(ship, burns, burns ? Math.Min(controls.Thrust, 1) : 0, burns && controls.Boost);
        return asked && !burns ? controls with { Thrust = 0, Boost = false } : controls;
    }

    /// <summary>Puts it out, as when the avionics that run it go dark.</summary>
    /// <param name="ship">The ship.</param>
    public static void PutOut(SimShip ship)
    {
        if (ship.Gauge(PowerNames.TorchLit) is not null)
        {
            Tell(ship, false, 0, false);
        }
    }

    private static void Tell(SimShip ship, bool burns, double throttle, bool boost)
    {
        ship.SetGauge(PowerNames.TorchLit, burns ? 1 : 0);
        ship.SetGauge(PowerNames.TorchThrottle, throttle);
        ship.SetGauge(PowerNames.TorchBoost, boost ? 1 : 0);
    }
}
