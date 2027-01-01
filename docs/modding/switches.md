# Switches, gauges, and pages to touch

A ship has **knobs**: whatever can be set by hand, such as a switch with two
positions or a selector with more. And it has **gauges**: numbers that its systems keep for
pages, and each other, to read. This guide builds `dimmer`, a page lit by a lamp. The
lamp's knob is on the pilot's armrest and on the page itself, and the lamp takes a moment to
follow it. All of it is in [`examples/dimmer/`](examples/dimmer/). Read [Pages for the
ship's displays](display-pages.md), [Rules, input and commands](simulation.md) and
[patches](patches.md) before this.

## One bus

A ship's panels and systems never call each other. They talk through the ship's bus:

- A panel or a page **pushes a change**: this knob, to that position.
- The simulation half takes it, and **pushes an update** for whatever changed, knobs and
  gauges alike, to everyone aboard.

So a page of yours can show and work any ship's system, the game's own included, by
knowing names, and your system can be worked from any panel.

## A knob

Knobs are in the ship's file, under `knobs`, and gauges under `gauges`. A
[module](patches.md) has the same two for its own. This patch adds one
of each to the Vera Rubin, puts the knob on a panel, and gives another panel a tab, of which
more below:

```json
{
    "target": "base:ships/vera_rubin.json",
    "changes": [
        {
            "op": "add",
            "path": "/knobs/dimmer_speed_light",
            "value": { "label": "SPEED LIGHT", "positions": ["OFF", "LOW", "HIGH"], "start": "LOW" }
        },
        { "op": "add", "path": "/displays/pilot_armrest_left/knobs/-", "value": "dimmer_speed_light" },
        { "op": "add", "path": "/gauges/-", "value": "dimmer_glow" },
        { "op": "add", "path": "/displays/pilot_control_left/pages/-", "value": "dimmer:lamp" }
    ]
}
```

| Key | What it is |
| --- | --- |
| `label` | what a panel writes beside it, for people |
| `positions` | the names of what it can be set to, two at least; the first is off |
| `start` | the one it is in as the game begins |

The name is how everything finds it. All mods share a ship's knobs and gauges, so begin
yours with your mod's id.

A **panel** is a display with a list of `knobs`. The game's page
`base:switches` draws a row for each of them, and grows with the list: the small panels on
the armrests have room for three at the most, and the pilot's right one has those.

## A system

A system belongs to the simulation half. It reads knobs and sets gauges, for each ship that
has them:

```csharp
public void OnStep(in SimStep step)
{
    foreach (SimShip ship in step.Ships)
    {
        // Null on a ship that the patch does not change.
        if (ship.Knob("dimmer_speed_light") is not { } knob || ship.Gauge("dimmer_glow") is not { } glow)
        {
            continue;
        }
        double wanted = knob.Position switch
        {
            "OFF" => 0,
            "LOW" => 0.35,
            _ => 1,
        };
        double most = PerSecond * step.Seconds;
        ship.SetGauge("dimmer_glow", glow.Value + Math.Clamp(wanted - glow.Value, -most, most));
    }
}
```

A knob's `Position` is the name of the one it is in, `Index` its number from 0, and `IsOn`
whether it is in any but the first. A gauge has a `Value`, 0 until it is set, in whatever
unit you say it has. Pages hear of it once the step is over.

`SimShip.Turn` turns a knob from inside, as a breaker does that trips. The Vera Rubin's
power, in `mods/base/Power`, is a larger system made the same way; `PowerNames` has its
knobs and gauges, such as `power_draw`, in watts. In
`mods/base/Drive`, `TorchNames` has the torch's, `CandleNames` the candles', and `TankNames`
the tanks', such as `ship_mass`, in kilograms.

## Power, cooling and propellant

A module's file says under `ports` what it takes from the ship and gives her. This is from the
Vera Rubin's torch, [`modules/vera_rubin_torch.json`](../../mods/base/modules/vera_rubin_torch.json):

```json
"ports": {
    "power":      { "torch": { "breaker": "torch_power" } },
    "heat":       { "torch": { "most_held": 2.0e9 } },
    "propellant": { "torch_neon": { "tank": "neon" }, "torch_pellets": { "tank": "pellets" } }
}
```

Each port gets gauges, called after it. Your system sets some, and the ship sets the others
ten times a second. All mods share a ship's ports, so begin yours with your mod's id.

| Port | You set | The ship sets |
| --- | --- | --- |
| `power` | `_draw` and `_gives`, in watts | `_feed`: the most the bus can give, in watts, or 0 while you have no power. `_banks` and `_emptiest`: the joules behind it, in all banks and in the emptiest |
| `heat` | `_makes`, in watts | `_cooled`: the most watts the cooling could take. `_heat`: how much of `most_held` you still hold, 0 to 1. `_trip`: 1 once that was all of it, until the pilot resets the cooling |
| `propellant` | `_used`: every kilogram since the game began, which only grows | `_left`: the kilograms you may still take |

So a lamp of 2 kW sets `lamp_draw` to 2000 and shines while `lamp_feed` is over 0. Nothing stops
a system that ignores `_feed`, `_trip` or `_left`: that is yours to do.

- `breaker` is a knob, which has to be on for the port to have power. Give it the positions
  `["OFF", "A", "B", "A+B"]`, and the crew puts it on either bus with it, or on both, which it
  then takes from by the banks on each. Leave out `A+B` for one bus at a time. Or name a `bus`, `a` or `b`, to be
  wired to that for good: then `breaker` is a switch, or left out for a port that always has
  power while a bank feeds the bus. The emergency battery feeds no port.
- What you give a bus carries its load and charges the banks on it. With none on, it is lost.
- With `"reserve": true`, a propellant port may take what the tank keeps for landing on.
- A ship without power, cooling or tanks cannot have a module with a port to them, and the game
  stops and says so.

[Equipment that runs on the ship](modules.md) builds a reactor on two of them.

`PowerGauges`, `HeatGauges` and `PropellantGauges`, in `mods/base/Ports`, have these names for a
mod that uses the game's code. Make one once and keep it, since making it makes strings.

## Reading it on a page

A page asks the ship it draws for, by name:

```csharp
double glow = ship.Gauge("dimmer_glow")?.Value ?? 1;
Knob? light = ship.Knob("dimmer_speed_light");
```

## Something to press

`Touch` makes a rectangle of a page turn a knob to a position. It draws nothing and
says whether the player points there, so that the button can light up:

```csharp
bool pointed = canvas.Touch(x, 320, 200, 90, light, "HIGH");
canvas.Rectangle(x, 320, 200, 90, pointed ? new Colour(90, 80, 50) : new Colour(45, 40, 25));
```

The player presses with the left mouse button what is in the middle of their view, or,
having let go of the mouse with **Alt**, what is under its cursor. They reach only the
displays of the seat they are in.

A press is a command, so the knob turns at the next step of the simulation, for
everyone aboard. A page never changes one itself.

## A panel page of your own

`context.Displays.RegisterPanel("name", page)` adds a page for panels. It draws
from `canvas.Knobs`, the knobs of the panel it is on, or any others it finds by name.

A panel shows one page and has no tabs, unless the ship's file gives it `pages`: the full
names of those it has tabs for, its first `page` among them. The pilot's two control panels
do, so `dimmer` puts a page of its own on the left one, a tab after the power's, the cooling's
and the hull's, with the last line of its patch:

```json
{ "op": "add", "path": "/displays/pilot_control_left/pages/-", "value": "dimmer:lamp" }
```

The tab says `LAMP`; `RegisterPanel`'s `label` would change that. With tabs, a page has 460
units of the height, as on a display, and without them all 512.

## Power

A display, or a dome in the ship's `domes`, may have a list called `power`: the knobs and
gauges that must all be on for it to be lit. A gauge is on while it is over 0. One without
the list is always lit. The Vera Rubin's displays want their seat's switch and
`avionics_live`, a gauge of her power system.

## Something that glows

A material can glow by how hot a gauge says it is, in kelvin. This is the Vera Rubin's
radiator skin, in her file:

```json
"glows": {
    "skin": { "model": "hull", "material": "VR_Skin_Hot", "gauges": ["hull_1", "hull_2", "hull_1", "hull_2"], "luminance": 10000 }
}
```

`material` is its name in the model's glTF, where it needs an emission map: a mask over the
glow, white where all of it shows. `gauges` is one for the whole material, or four for the
quarters around the ship, at +X -Z, -X -Z, -X +Z and +X +Z. `luminance` is how bright it is
at 1834 K, in candela a square metre. The model must be one that is not `on` another.

A model may ask for others at its nodes, as the hot bay does for four copies of one candle.
`marker` names such a node: the material is then in the model that goes there, and only that
copy glows. This is the nozzle of one candle:

```json
"nozzle_a": { "model": "hotbay", "marker": "Candle_A", "material": "VR_Nozzle", "gauges": ["candle_a_kelvin"], "luminance": 10000 }
```

A mod's system sets such a gauge as any other. The two above are the cooling's, in
`mods/base/Cooling`, and `CoolingNames` has the rest of what it says.

## Something that moves

A part of a model can move by a gauge, if its node in the glTF has a joint: extras with
`"joint"`, `"hinge"` or `"slide"`, and `"axis"`, one of the node's own, such as `"-Y"`. These
are the Vera Rubin's legs and feet, in her file. A module may have `moves` too:

```json
"moves": {
    "legs_inner": { "model": "hull", "parts": ["Leg_1_Inner", "Leg_2_Inner"], "gauge": "legs_out", "when": [0, 1], "to": [-4.07, 0] },
    "legs_feet": {
        "model": "hull", "parts": ["Leg_1_Foot", "Leg_2_Foot"], "with": ["Leg_1_Inner", "Leg_2_Inner"],
        "gauge": "legs_out", "when": [0.3, 1], "to": [-10.69, 0]
    }
}
```

| Key | What it is |
| --- | --- |
| `model` | which of the ship's `models` the parts are in |
| `parts` | the names of their nodes |
| `gauge` | the one they go by |
| `when` | two of its values, the lower first; beyond them nothing moves further |
| `to` | where the parts are at each, **from how they were modelled**: metres along the axis of a slide, degrees about that of a hinge |
| `with` | for parts that go along with another one beside them: that one, for each. Left out otherwise |

One gauge can move several things one after another, by what each has in `when`: a foot
turns only once its leg is out of the tail. A part has one move at the most.

Any system can set the gauge. For a switch and a time there is no need of one: `actuators`, in
the ship's file, has the game do it.

```json
"actuators": {
    "legs_out": { "knob": "legs", "seconds": 8, "power": ["avionics_live"] }
}
```

That makes the gauge `legs_out`, which goes to 0 while the knob is in its first position and to 1
in any other, in 8 seconds from one end to the other. It stops where it is while something in `power` is off;
leave that out for one that always works.

Every ship that flies has the gauges `stick_pitch` and `stick_roll`, -1 to 1, and
`throttle_lever`, 0 to 1, which stand as her controls do. Hers move the stick and the throttle at the
pilot's hands.

It is all for the eye. What collides with a part is where it was modelled, and only the ship
that the player flies moves anything.

## Something that burns

A **plume** is what an engine blows out. This is the torch's, in its module; a ship's own file
has none:

```json
"plumes": {
    "torch": {
        "at": [0, -0.1, 0], "along": [0, -1, 0], "radius": 2.3, "length": 70, "luminance": 22000, "light": 2.0e6,
        "strength": "torch_plume", "neon": "torch_plume_neon", "pulses": "torch_rate"
    }
}
```

| Key | What it is |
| --- | --- |
| `at` | the middle of the nozzle's end, in metres from the slot |
| `along` | which way it blows |
| `radius`, `length` | the nozzle's, and how far the plume reaches at a strength of 1, in metres |
| `luminance` | how bright it is at 1, in candela a square metre |
| `light` | what it gives the hull around it at 1, in candela; 0 for none |
| `strength` | a gauge: 0 for nothing, 1 for all of the above, and more for more |
| `neon` | a gauge from 0, blue-white, to 1, orange-red. May be left out |
| `pulses` | a gauge, how many a second it flickers with. May be left out, for a steady one |

It pushes nothing: thrust is the flight system's.

A knob or gauge that is not declared, or a start that is not one of the positions, stops the
game as it begins, with a report that names it.
