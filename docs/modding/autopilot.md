# An autopilot

This guide builds `prograde`: a switch that turns the ship until her bow is the way she goes,
and keeps it there until the pilot moves the stick. All of it is in
[`examples/prograde/`](examples/prograde/). To try it, copy that folder to `mods/` and build.
Read [Rules, input and commands](simulation.md), and its part on flying a ship, before this.

## The switch

It is a knob, which a patch adds to the ship and puts on the pilot's right armrest. The page
there draws a row for each knob it is given, so there is no page to write and no client half.

```json
{ "op": "add", "path": "/knobs/prograde_hold", "value": { "label": "PROGRADE", "positions": ["OFF", "HOLD"], "start": "OFF" } },
{ "op": "add", "path": "/displays/pilot_armrest_right/knobs/-", "value": "prograde_hold" }
```

## Working the controls

The game puts what the pilot asks in `ship.Controls`, and this mod comes after it, because
`base` is among its `dependencies`:

```csharp
public void OnControls(in SimStep step)
{
    foreach (SimShip ship in step.Ships)
    {
        if (ship.Knob("prograde_hold") is not { IsOn: true } hold)
        {
            continue;
        }
        FlightControls pilot = ship.Controls;
        bool moved = Math.Abs(pilot.Turn.X) > Moved || Math.Abs(pilot.Turn.Y) > Moved || Math.Abs(pilot.Turn.Z) > Moved;
        if (moved || ship.Gauge("avionics_live") is { Value: 0 })
        {
            ship.Turn(hold, "OFF");
            continue;
        }
        if (ship.Velocity.Length < Slowest)
        {
            continue;
        }
        ship.Controls = pilot with { Turn = TurnTo(ship.Rotation.Inverse.Rotate(ship.Velocity)), Assist = true };
    }
}
```

- **Read before you write.** What is in `Controls` is still the pilot's, so that is where to
  see whether they want the ship back.
- **Change only what is yours.** `with` keeps the lever and the thrusters as the pilot has them:
  they can burn while it holds.
- **Turn your own switch off** when you let go. The panel shows it, and nothing starts again by
  itself later.
- Without avionics nobody's controls answer. It could stay on and wait, but then the ship
  would start to turn as soon as they are back.

## Which way, and how fast

`Velocity` is about the body that pulls on her, along the world's axes, and the stick turns the ship about her own, so
`Rotation.Inverse` brings the one into the other. There the bow is +Y. The cross product of
the two directions is the axis to turn about, and the angle between them how far.

With flight assist on, `Turn` asks for a rate, and the thrusters work toward it as hard as they
can. Full stick all the way would swing past, since she takes a quarter turn to stop from
that. So the stick goes down with the root of the angle, which is what steady braking looks
like, and a little `Ease` lets it come to rest instead of swinging to and fro:

```csharp
double stick = Math.Min(Math.Sqrt(Ease * Ease + angle / SlowFrom) - Ease, 1);
```

Last, an axis in the ship's frame becomes a stick: nose up is a turn about -X, nose right one
about +Z.

## What it cannot do

It asks what a pilot could ask. It turns no faster than she can, and a mod that works the
lever still needs a torch that is lit, fed and cooled. There is no way to push a ship of the
game's with anything but her engines.
