# Ship systems

What a ship runs on. So far that is power; cooling is next (`docs/roadmap.md`, step
5). The knobs and panels it is worked by are in `docs/instruments.md`, and how a mod
reads and sets any of it in `docs/modding/switches.md`.

## The bus

Everything on a ship talks through one bus, by decision: aboard, it is one. `ShipBus` in
Encke.Api has two ends, and each has a copy of every ship's knobs, gauges and
displays (`ShipSignals`).

- **Panels push changes**: `encke:turn_knob` and `encke:show_page`, commands that arrive
  before the next step. A touch, a scenario's step and a mod's page all send the same
  ones.
- **The simulation pushes updates**: a `ShipUpdate` for each knob, gauge or page that
  changed. They are written down as they happen and delivered once the step is over
  (`ShipBus.Publish`). One that is set to what it was says nothing.
- Systems read each other there as well, within the step: flight asks the gauge
  `avionics_live`, not the power system.

Neither end sees the other's objects, so a new panel needs nothing but names, and in
multiplayer the updates are what goes over the network. Not built, for then: a player who
joins needs every value once, since updates carry changes only.

A **gauge** is a number that a system keeps for everyone to read. Its ship's plan
declares it (`ShipPlan.Gauges`), the simulation half sets it (`SimShip.SetGauge`), and
its unit is whatever the system says. `power` of a display or a dome names knobs and
gauges alike; a gauge is on while it is over 0.

## Power

`mods/base/Power/PowerSystem.cs`, one for each ship whose file has `power`. It ticks ten
times a second, counted in physics steps, and at once when a knob turns, with the ticks
counted on from there. So what follows a press is the same however long the ship stood
before it, which captures rely on.

The Vera Rubin has no reactor apart from her torch, so with that out she lives on her
**banks**: four superconducting rings of 5 GJ. Banks 1 and 3 are on bus A and 2 and 4 on
bus B, which splits the two in Engineering that share a vent. The **cells** are a small
battery to start by. The figures are in `ships/vera_rubin.json`; those for the banks,
the relight reserve and the 200 kW she draws are from the author's notes.

The start, in the order of the panel, left to right:

1. The battery, on the armrest. It lights the panel.
2. Bus A, which the cells can feed, and little more.
3. Bank 1 to PRE, until its current leads are cold, about 12 seconds; then ON.
4. Bus B and bank 2 the same way. The other two banks when there is time.
5. Avionics A and B. Now the displays and domes can be lit, and the ship flies.

Decided:

- **A mistake costs time, never the ship.** The breakers refuse what would quench a ring,
  so a bank with warm leads trips, and stays off until RESET. Asking the cells for more
  than they give browns out every bus that they feed.
- **No start is impossible.** Cells that ran down let go of the buses, and a ring
  charges them again far enough to try. Only four empty rings strand her.
- **The rings pay for their own cold**, 5 kW each, on or off. A parked ship runs down, over
  about eleven days.
- The banks begin full, there being no station to charge at. Nothing recharges them yet.
- **Without avionics nothing flies**: the seat's controls and flight assist go through
  them. She coasts and keeps her spin. A ship without `power`, such as the torchship,
  needs none.
- The **tie** lets one side feed both buses. It is the quick way up, and nothing stands
  between the two sides then.

LASTS on the panel is the **dark clock**: how long the banks stay over the relight reserve
at what they give now. Under it the torch cannot be lit, once lighting it is something
that takes energy.

## Known gaps

- The torch neither needs the banks nor feeds the ship. Both come with its start, on the
  right control panel.
- The coils' own temperature, quenches, dumping a ring and venting wait for cooling. The
  panel shows only the leads'.
- `house` and `avionics` are loads and nothing more: a dark bus B costs the ship nothing
  but its redundancy.
- The hookup to a station or another ship waits for docking.
- Only the pilot's seat has the panel. The knobs are the ship's, so a copilot's needs an
  entry in the ship's file alone.
- How the power stands is not saved, as nothing is until step 6.
