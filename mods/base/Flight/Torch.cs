using Encke.Base.Power;

namespace Encke.Base.Flight;

/// <summary>
/// Whether the main drive burns: what the power system has for it, against what the
/// lever asks. It keeps nothing of its own; that the torch is lit is a gauge, as
/// everything else about it.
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
    /// give. Burning, it feeds its own drivers, and any live feed will do. The
    /// thrusters are not the torch's, and always answer.
    /// </remarks>
    /// <param name="ship">The ship. One without a power system has a torch that asks for nothing.</param>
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
        bool burns = asked && feed.Value > 0 && (lit.Value > 0 || feed.Value >= start.Value);
        ship.SetGauge(PowerNames.TorchLit, burns ? 1 : 0);
        return asked && !burns ? controls with { Thrust = 0, Boost = false } : controls;
    }

    /// <summary>Puts it out, as when the avionics that run it go dark.</summary>
    /// <param name="ship">The ship.</param>
    public static void PutOut(SimShip ship)
    {
        if (ship.Gauge(PowerNames.TorchLit) is not null)
        {
            ship.SetGauge(PowerNames.TorchLit, 0);
        }
    }
}
