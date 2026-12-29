using Encke;

namespace Prograde;

// Turns the ship until her bow is the way she goes, and keeps it there, by the same
// controls as her pilot. It lets go when they move the stick.
public sealed class ProgradeSimMod : ISimMod
{
    // The stick is the pilot's again past this.
    private const double Moved = 0.1;

    // Slower than this, in metres a second, there is no way she goes.
    private const double Slowest = 1;

    // From here on, in radians, it turns slower and slower. At full stick she needs a
    // quarter turn to stop, and this is a little more.
    private const double SlowFrom = 100 * Math.PI / 180;

    // How gently it comes to rest. At 0 it would brake as hard as she can to the very end,
    // and swing to and fro there.
    private const double Ease = 0.05;

    private ModLog _log = null!;

    public void OnSimStart(SimContext context) => _log = context.Mod.Log;

    // Before any mod's OnStep, and after the game has put there what the pilot asks, since
    // mod.json depends on the game.
    public void OnControls(in SimStep step)
    {
        foreach (SimShip ship in step.Ships)
        {
            // Null on a ship that the patch does not change.
            if (ship.Knob("prograde_hold") is not { IsOn: true } hold)
            {
                continue;
            }
            // Without avionics nobody's controls answer. It would be a surprise if it took
            // over again as soon as they are back.
            FlightControls pilot = ship.Controls;
            bool moved = Math.Abs(pilot.Turn.X) > Moved || Math.Abs(pilot.Turn.Y) > Moved || Math.Abs(pilot.Turn.Z) > Moved;
            if (moved || ship.Gauge("avionics_live") is { Value: 0 })
            {
                ship.Turn(hold, "OFF");
                _log.Info($"{ship.Id}: prograde let go");
                continue;
            }
            if (ship.Velocity.Length < Slowest)
            {
                continue;
            }

            // Only the turn. The lever and the rest stay as the pilot has them. Flight
            // assist makes of the turn a rate, which is what this works out.
            ship.Controls = pilot with { Turn = TurnTo(ship.Rotation.Inverse.Rotate(ship.Velocity)), Assist = true };
        }
    }

    // The stick that brings the bow to a direction, both in the ship's own frame.
    private static Vec3 TurnTo(Vec3 direction)
    {
        // About which axis the bow, +Y, has to turn, and how far.
        Vec3 axis = Vec3.Cross(new Vec3(0, 1, 0), direction);
        double angle = Math.Atan2(axis.Length, direction.Y);
        if (axis.Length < 1e-9)
        {
            // It is there, or right behind her, where one way is as good as another.
            axis = new Vec3(-1, 0, 0);
        }
        double stick = Math.Min(Math.Sqrt(Ease * Ease + angle / SlowFrom) - Ease, 1);
        Vec3 spin = axis * (stick / axis.Length);

        // Nose up is a turn about -X, nose right about +Z, and a roll about +Y, of which
        // it wants none.
        return new Vec3(-spin.X, spin.Z, 0);
    }
}
