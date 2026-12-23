using Encke.Base.Flight;
using Encke.Base.World;

namespace Encke.Base;

/// <summary>
/// The game's rules: so far, what is in the world as it begins, who flies a ship
/// and what its engines do about it. With several players only the host runs
/// this, for all of them.
/// </summary>
public sealed class BaseSimMod : ISimMod
{
    private readonly Helm _helm = new();

    // Of the ships this mod built. Looked up, and never gone through.
    private Dictionary<ShipId, FlightLimits> _limits = [];

    /// <inheritdoc/>
    public void OnSimStart(SimContext context)
    {
        _limits = SceneBuilder.Build(context.Mod, context.World);

        ModLog log = context.Mod.Log;
        context.Commands.Handle("take_seat", (PlayerId from, in TakeSeat command) =>
        {
            if (!_helm.Take(command.Ship, from))
            {
                log.Info($"{from} cannot take the seat of {command.Ship}: {_helm.Pilot(command.Ship)} is in it");
            }
        });
        context.Commands.Handle("leave_seat", (PlayerId from, in LeaveSeat command) => _helm.Leave(command.Ship, from));
        // Sent every frame, so one that is refused is not worth a line: it is
        // also what a player sends in the moment before hearing they are not
        // the pilot.
        context.Commands.Handle("fly_ship", (PlayerId from, in FlyShip command) => _helm.Fly(command.Ship, from, command.Controls));
    }

    /// <inheritdoc/>
    public void OnStep(in SimStep step)
    {
        foreach (SimShip ship in step.Ships)
        {
            // Another mod's ship, which that mod built, is that mod's to fly.
            if (!_limits.TryGetValue(ship.Id, out FlightLimits? limits))
            {
                continue;
            }
            FlightControls controls = _helm.Controls(ship.Id);
            FlightDemand demand = FlightController.Fly(limits, in controls, ship.Spin, step.Seconds);
            ship.Fly(demand.Acceleration, demand.Spin);
            ship.ShowControls(Math.Clamp(controls.Thrust, -1, 1), controls.Boost, controls.Assist);
        }
    }
}
