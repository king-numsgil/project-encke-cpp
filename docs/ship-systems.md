# Ship systems

What a ship runs on. So far that is power and cooling; the torch's own start is next
(`docs/roadmap.md`, step 5). The knobs and panels it is worked by are in `docs/instruments.md`, and how a mod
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
5. Avionics A. Now the displays and domes can be lit, and the ship answers her stick, on
   the thrusters. Avionics B is the spare, for when bus A is lost.
6. The tie, and a third bank. With the coolant flowing (below), TORCH can then light the
   main drive.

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
- **A ring gives a gigawatt and no more**, by its leads. The torch's drivers want 2.76 GW
  to light, ten pulses a second of 276 MJ: three rings, so never one side alone, and still
  possible with a ring lost. Lit, it feeds its own drivers, and burns on with the tie open
  for as long as bus A is live. `mods/base/Flight/Torch.cs` decides it.
- **What each bus feeds**: A the torch, B the candles, and the fold and slipspace drives
  after them, with a set of avionics each. So a lost side A leaves the candles to land on.
  A load gets its button when there is something behind it.

LASTS on the panel is the **dark clock**: how long the banks stay over the relight reserve
at what they give now. Under it the torch cannot be lit, once lighting it is something
that takes energy.

## Cooling

`mods/base/Cooling/CoolingSystem.cs`, for a ship whose file has `cooling`, stepped after her
power. It ticks as that does (`SystemTicks`). What it draws goes on the bus as
`bus_a_cooling` and `bus_b_cooling`, which the power system adds to each bus's load, and what
the torch burns at comes from there too.

The torch's heat goes into two loops of lithium, and by those into the hull, which radiates
it. Pumps 1 and 2 are on loop 1 and 3 and 4 on loop 2, the odd ones on bus A and the even
ones on bus B. Loop 1's heater is on bus A, loop 2's on bus B. Each loop heats two opposite
quarters of the hot skin, which glow with it (`docs/renderer.md`).

The start, on the panel's other tab, with the banks on: both loops to HEAT, about 30
seconds until the lithium melts, then the pumps. It fits into the wait for the other banks.

Decided:

- **Two loops with two pumps each**, so that everything lost costs something else. One pump
  a loop carries the cruise, to about 11 pulses a second, and both the boost. A lost pump
  costs the boost. A lost bus takes a pump of each loop, and she still cruises. A lost loop takes
  half the skin: the other half holds about 5 pulses a second for good.
- **The pumps keep up by themselves.** Each draws half a megawatt at least and 2 MW at most,
  with the square of the heat it moves: 2 MW for all four at cruise. The banks carry them
  until the torch feeds the ship.
- The loops are pressurized, to 20 or 30 atmospheres, so the lithium never boils.
- **A pump on frozen lithium trips** until RESET, and nothing worse. The heater holds what it
  melted for little. Left alone a loop freezes again after a quarter of an hour.
- **The torch does not light without a loop that flows.** One that loses its coolant burns
  on, and what the loops do not carry stays in it until it trips: within 3 seconds with no
  pump at all, 14 at full thrust on one loop. RESET clears that, and lets it light again.
- **The hull takes its time.** It is green to 2000 K, orange to 2200 and red over that. Cruise
  settles a little under 2000. Boosted from there, it is orange after some 8 seconds, and
  settles under the red. Only one loop alone, pushed hard, gets to the red, and so far that
  costs nothing.
- Rough numbers that make sense are enough: this is not a thermal simulation.

## Decided, not built

In the order they come, each to be tried before the next.

**The torch**, on the right control panel, a tab beside the candles'. From left to right:
nozzle field, pellet feed, drivers, ignition, tap. The throttle is the pulse rate, 10 a
second at full, and boost overclocks it to 15. Doping, neon for thrust, is a selector, OFF,
AUTO, which empties both tanks together, or MANUAL, and a ratio. The tanks drain, and the ship
gets lighter. The lever at zero stops the pulses, and lighting it again costs 1.38 GJ, with the
drivers kept warm meanwhile, which draws power. Lighting it without the nozzle's field is
refused, unless a guarded override is used, and then it wrecks the bell.

**The candles**, on the panel's other tab, lit one at a time from bus B alone.

## Known gaps

- Lighting the torch asks for the banks' power and takes nothing from them, and burning, it
  gives the ship none. Both come with its start, on the right control panel.
- The coils' own temperature, quenches, dumping a ring and venting are not simulated. The
  panel shows only the leads'.
- With all four pumps on, the banks last a few hours, not a day, and nothing charges them
  until the torch does.
- The heat is the torch's alone: the ship's own, the Sun's and what comes up off a planet
  are left out, and the bell does not glow. A hull over its limit suffers nothing.
- The pumps and the pipes modelled in Engineering and the hot bay show none of this.
- `house` and `avionics` are loads and nothing more: a dark bus B costs the ship nothing
  but its redundancy.
- The hookup to a station or another ship waits for docking.
- Only the pilot's seat has the panel. The knobs are the ship's, so a copilot's needs an
  entry in the ship's file alone.
- How the power stands is not saved, as nothing is until step 6.
