# Equipment that runs on the ship

This guide builds `reactor`: a small reactor in a slot of its own on the Vera Rubin. It
takes power from a bank to start, then gives the ship 2 MW and makes heat, and stops by
itself if nothing takes that. All of it is in [`examples/reactor/`](examples/reactor/). To
try it, copy that folder to `mods/` and build. Read [patches](patches.md) and
[switches and gauges](switches.md) before this.

## A slot, and something in it

A ship's file says which slots it has, and the loadout what is in each. Two patches add to
both:

```json
{ "op": "add", "path": "/slots/reactor_bay", "value": { "fits": "reactor_bay", "at": [0, 0, 0], "panel": "pilot_control_right" } }
```

```json
{ "op": "add", "path": "/modules/reactor_bay", "value": "reactor:plant" }
```

`panel` is the ship's panel that the module's switches and pages go on. `at` is where its
models would go; this one has none. To replace a piece of the game's equipment instead, leave
the slots alone, give your module the same `fits`, and `replace` the entry in the loadout.

## The module

[`modules/plant.json`](examples/reactor/modules/plant.json) has all that comes and goes with
it:

```json
"mass": 8000,
"ports": {
    "power": { "reactor": { "bus": "b", "breaker": "reactor_breaker" } },
    "heat":  { "reactor": { "most_held": 1.2e8 } }
},
"knobs": {
    "reactor_breaker": { "label": "BREAKER", "positions": ["OFF", "ON"], "start": "OFF" },
    "reactor_run":     { "label": "RUN",     "positions": ["OFF", "ON"], "start": "OFF" }
},
"gauges": ["reactor_started"],
"plumes": {
    "vent": {
        "at": [3.4, -0.2, 3.4], "along": [0, -1, 0], "radius": 0.1, "length": 3, "luminance": 2000, "light": 0,
        "strength": "reactor_started"
    }
},
"pages": ["reactor:reactor"]
```

A **port** is where it is connected to the ship. Each is a few gauges, called after it: a
power port `reactor` has `reactor_draw`, `reactor_gives`, `reactor_feed` and two more.
This one is wired to bus B; without `bus`, the breaker would say which it is on.
[Power, cooling and propellant](switches.md#power-cooling-and-propellant) lists them all.
Those gauges are there by themselves; `gauges` is for any others.

The **plume** is a wisp of gas that leaves the tail, as strong as the gauge it names.
[Something that burns](switches.md#something-that-burns) has the rest about those.

## What it does

The file says what the reactor is, and code what it does. It is a system like any other: it
reads knobs and gauges, and sets gauges.

```csharp
double started = Read(ship, "reactor_started");
bool powered = Read(ship, "reactor_feed") > 0;
started = !run.IsOn ? 0
    : started >= 1 ? 1
    : powered ? Math.Min(started + step.Seconds / _config.StartSeconds, 1)
    : 0;

bool runs = started >= 1;
ship.SetGauge("reactor_started", started);
ship.SetGauge("reactor_draw", run.IsOn && !runs ? _config.StartPower : 0);
ship.SetGauge("reactor_gives", runs ? _config.Gives : 0);
ship.SetGauge("reactor_makes", runs ? _config.Heat : 0);
```

The ship does the rest. Her power system adds the draw to bus B's load, and charges the banks
with what the bus does not use. Her cooling takes the heat to the hull with the torch's.

What the ship cannot do is stop it. She says that it holds all the heat it can, and the
reactor has to listen:

```csharp
if (Read(ship, "reactor_trip") > 0)
{
    ship.Turn(run, "OFF");
}
```

The trip lasts until the pilot presses RESET on the cooling's page, so until then the switch
does not stay on.

- **Go by the knob, not the ship.** `OnStep` is given every ship, and those without the module
  have no knob `reactor_run`.
- **Keep what you can in gauges.** The page needs them anyway, and then there is nothing to
  keep for each ship.
- **Figures go in a file of yours**, here `config/plant.json`. The module's file is the
  game's kind, and an unknown key in it is an error.
- **Mind what cooling costs.** A pump takes half a megawatt at the least, and lithium has to be
  melted first. Much under a megawatt, a reactor does not pay for its own cooling.

## Its page

`pages` names it, and the client half registers it for panels, under that name without the
mod's id:

```csharp
context.Displays.RegisterPanel("reactor", new ReactorPage());
```

It becomes a tab after those of the slots before it. The power panel has no room for more
breakers, so a module shows its own.
