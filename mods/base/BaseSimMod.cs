using Encke.Base.Flight;
using Encke.Base.Power;
using Encke.Base.World;

namespace Encke.Base;

/// <summary>
/// The game's rules: so far, what is in the world as it begins, a ship's power, cooling,
/// torch and candles, who flies it and what its engines do about it. With several players only
/// the host runs this, for all of them.
/// </summary>
public sealed class BaseSimMod : ISimMod
{
    private readonly Helm _helm = new();

    // The ships this mod built. Looked up, and never gone through.
    private readonly Dictionary<ShipId, FlyingShip> _flying = [];

    // The same and those that do not fly, in the order they came, for a save.
    private BuiltScene _scene = new([], []);

    /// <inheritdoc/>
    public void OnSimStart(SimContext context)
    {
        _scene = SceneBuilder.Build(context.Mod, context.World, context.Saved);
        foreach (PlacedShip ship in _scene.Ships)
        {
            if (ship.Flying is not null)
            {
                _flying.Add(ship.Id, ship.Flying);
            }
        }
        foreach (SavedShip ship in context.Saved?.Ships ?? [])
        {
            _helm.SetAssist(ship.Id, ship.Read("assist", true));
        }

        ModLog log = context.Mod.Log;
        context.Commands.Handle("take_seat", (PlayerId from, in TakeSeat command) =>
        {
            if (!_helm.Take(command.Ship, from))
            {
                log.Info($"{from} cannot take the seat of {command.Ship}: {_helm.Pilot(command.Ship)} is in it");
            }
        });
        context.Commands.Handle("leave_seat", (PlayerId from, in LeaveSeat command) => _helm.Leave(command.Ship, from));
        context.Commands.Handle("toggle_assist", (PlayerId from, in ToggleAssist command) =>
        {
            if (_helm.ToggleAssist(command.Ship, from))
            {
                log.Info($"flight assist: {(_helm.Controls(command.Ship).Assist ? "on" : "off")}");
            }
        });
        // Sent every frame, so one that is refused is not worth a line: it is
        // also what a player sends in the moment before hearing they are not
        // the pilot.
        context.Commands.Handle("fly_ship", (PlayerId from, in FlyShip command) => _helm.Fly(command.Ship, from, command.Controls));
    }

    /// <inheritdoc/>
    public void OnSave(SaveWriter save)
    {
        _scene.Save(save);

        // Who is in a seat is not saved: they sit down again as the game is loaded.
        foreach (PlacedShip ship in _scene.Ships)
        {
            save.Write(ship.Id, "assist", _helm.Controls(ship.Id).Assist);
        }
    }

    /// <inheritdoc/>
    public void OnControls(in SimStep step)
    {
        // What the pilot asks. A mod that depends on this one may change it after.
        foreach (SimShip ship in step.Ships)
        {
            if (_flying.ContainsKey(ship.Id))
            {
                ship.Controls = _helm.Controls(ship.Id);
            }
        }
    }

    /// <inheritdoc/>
    public void OnStep(in SimStep step)
    {
        foreach (SimShip ship in step.Ships)
        {
            // Another mod's ship, which that mod built, is that mod's to fly.
            if (!_flying.TryGetValue(ship.Id, out FlyingShip? flying))
            {
                continue;
            }
            if (SystemClock.Ticks(step.Number))
            {
                flying.Tick(ship, SystemClock.StepsPerTick * step.Seconds);
            }

            // The controls go through the avionics, and flight assist is theirs.
            // Without them nothing answers, whoever asks: the torch goes out, and
            // she coasts, but for candles, which idle. A ship without a power system
            // has no such gauge, and always answers.
            bool dark = ship.Gauge(PowerNames.AvionicsLive) is { Value: 0 };
            FlightControls controls = dark ? FlightControls.Centred(assist: false) : ship.Controls;
            MainDrive? main = flying.Step(ship, in controls, step.Seconds);
            if (dark)
            {
                if (main is { Acceleration: > 0 } idling)
                {
                    ship.Fly(new Vec3(0, idling.Acceleration, 0), ship.Spin);
                }
                ship.ShowControls(0, boost: false, assist: false);
                continue;
            }
            FlightDemand demand = FlightController.Fly(flying.Limits, in controls, ship.Spin, step.Seconds, main);
            ship.Fly(demand.Acceleration, demand.Spin);
            // The lever as it is held, or as an autopilot has it, whether or not
            // anything answers.
            ship.ShowControls(Math.Clamp(controls.Thrust, -1, 1), controls.Boost, controls.Assist);
        }
    }
}
