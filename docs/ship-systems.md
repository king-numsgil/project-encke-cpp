# Ship systems

What a ship runs on. So far that is power, cooling, the torch and the candles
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

## What is the hull's, and what a module's

A ship's file has what nobody swaps: power, cooling and tanks, and the knobs those need.
The Vera Rubin has three slots, for the torch, the candles and the RCS, and each module
brings all that goes with it: its figures, knobs, gauges, glows, and its page, which becomes
a tab of the panel that the slot names. `Shipyard` puts them together, and `FlyingShip`
runs them.

- **A figure that depends on a module is in the module, or worked out from it.** The torch's
  file has its heat. What the banks must keep is `BuiltShip.RelightReserve` and `BankFloor`,
  from the torch that is fitted: one light between them, and in each, while the candles are
  heated, its part of two.
- The lever's selector is the hull's, since it is about both engines.
- Every slot has to be filled. Candles do without a torch, but not without power and tanks,
  and a torch not without cooling either.
- Slots for the banks and the pumps were left for later.

## Ports

What a module takes from the ship or gives her goes through **ports**, which its file
declares under `ports` (`mods/base/Ports`). The ship's systems add up what is declared and
know no module by name. The torch, the candles and the cooling's own pumps have no other
way, so a mod's module can do whatever they do.

| Kind | At the other end | The module says | The ship answers |
| --- | --- | --- | --- |
| `power` | a bus | `_draw`, `_gives`, in watts | `_feed`, the bus's limit or 0; `_banks` and `_emptiest`, the charge behind it |
| `heat` | the lithium loops | `_makes`, in watts | `_cooled`, what the loops could take; `_heat`, what it still holds, 0 to 1; `_trip` |
| `propellant` | a tank | `_used`, in kilograms since the game began | `_left` |

- **A port is a few gauges on the bus**, called after it: the power port `torch` has
  `torch_draw`. So it needs no API of its own, and any page can show it.
- **A power port** names its bus, and a knob as its breaker if it wants one. Only one with
  `cells` can be fed by the battery; the pumps and heaters are the two so far. What a port gives
  goes through the banks on its bus, and counts for nothing while there are none.
- **A heat port** says what its module can hold. Heat that the loops do not take stays there,
  shared out by what each holds, and at the most it trips until the cooling's RESET. The module
  has to stop by itself.
- **A propellant port** leaves what the tank keeps for landing, unless it has `reserve`. It
  counts up what it has used, instead of saying it per tick, so that no order of mods and
  ticks can lose or double any.
- They are gone through in the order of the ship's slots, her own first, which keeps sums the
  same to the last digit on every run.
- Data needs no port: that is the bus. Ports joined by connections that can be cut were left
  for damage and repair.

## Power

`mods/base/Power/PowerSystem.cs`, one for each ship whose file has `power`.

By decision, every ship's systems go by one clock, `SystemClock`: ten ticks a second, every
sixth step, always a tenth of a second long. The tanks, power, cooling, the candles and the torch tick in that order.
Nothing ticks early: the bus's queue turns a knob before the next step, and the systems see
it at the next tick, a tenth of a second later at most. Only the lever, flight and the
physics go by the step. A scenario's `settle` ends on a tick, so that its presses fall at the
same place between two of them on every run, which captures rely on.

The Vera Rubin has no reactor apart from her torch, so with that out she lives on her
**banks**: four superconducting rings of 5 GJ. Banks 1 and 3 are on bus A and 2 and 4 on
bus B, which splits the two in Engineering that share a vent. The **cells** are a small
battery to start by. The figures are in `ships/vera_rubin.json`; those for the banks and
the 200 kW she draws are from the author's notes.

The start, in the order of the panel, left to right:

1. The battery, on the armrest. It lights the panel.
2. Bus A, which the cells can feed, and little more.
3. Bank 1 to PRE, until its current leads are cold, about 12 seconds; then ON.
4. Bus B and bank 2 the same way. The other two banks when there is time.
5. Avionics A. Now the displays and domes can be lit, and the ship answers her stick, on
   the thrusters. Avionics B is the spare, for when bus A is lost.
6. The tie, a third bank and TORCH, which gives the torch's own panel its power. The
   coolant comes before that lights (both below).

Decided:

- **A mistake costs time, never the ship.** The breakers refuse what would quench a ring,
  so a bank with warm leads trips, and stays off until RESET. Asking the cells for more
  than they give browns out every bus that they feed.
- **No start is impossible.** Cells that ran down let go of the buses, and a ring
  charges them again far enough to try. Only four empty rings strand her.
- **The rings pay for their own cold**, 5 kW each, on or off. DRAW on the pages counts that
  with what the buses take, so that LASTS is USABLE over DRAW. A parked ship runs down, over
  about eleven days.
- The banks begin full, there being no station to charge at. The torch's tap charges those
  that feed bus A, so with the tie shut all of them.
- **Without avionics nothing flies**: the seat's controls and flight assist go through
  them. She coasts and keeps her spin, and lit candles idle. A ship without `power`, such as the torchship,
  needs none.
- The **tie** lets one side feed both buses. It is the quick way up, and nothing stands
  between the two sides then.
- **A ring gives a gigawatt and no more**, by its leads. The torch's drivers want 2.76 GW
  to light, ten pulses a second of 276 MJ: three rings, so never one side alone, and still
  possible with a ring lost. Lit, its tap feeds its own drivers, and it burns on with the
  tie open for as long as a bank feeds bus A.
- **What each bus feeds**: A the torch, B the candles, and the fold and slipspace drives
  after them, with a set of avionics each. So a lost side A leaves the candles to land on.
  A load gets its button when there is something behind it.

LASTS on the panel is the **dark clock**: how long the banks stay over the relight reserve
at what they give now. Under it the torch cannot be lit. It says ON TAP while they lose
nothing.

## Cooling

`mods/base/Cooling/CoolingSystem.cs`, for a ship whose file has `cooling`, stepped after her
power. It draws by two ports of its own, `cooling_a` and `cooling_b`, and what heats it comes
in by the heat ports.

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
  while the torch is out.
- The loops are pressurized, to 20 or 30 atmospheres, so the lithium never boils.
- **A pump on frozen lithium trips** until RESET, and nothing worse. The heater holds what it
  melted for little. Left alone a loop freezes again after a quarter of an hour.
- **The lithium is as hot as its half of the hull, pumps or not**, since the pipes run through
  the skin. Under 500 K it no longer follows the hull, and only loses its own heat, so after a
  burn a loop freezes a quarter of an hour after the hull is down to that.
- **The torch does not light without a loop that flows.** One that loses its coolant burns
  on, and what the loops do not carry stays in it until it trips: within 3 seconds with no
  pump at all, 14 at full thrust on one loop. RESET clears that, and lets it light again.
- **The hull takes its time.** It is green to 2000 K, orange to 2200 and red over that. Cruise
  settles a little under 2000. Boosted from there, it is orange after some 8 seconds, and
  settles under the red. Only one loop alone, pushed hard, gets to the red, and so far that
  costs nothing.
- Rough numbers that make sense are enough: this is not a thermal simulation.

## The torch

`mods/base/Drive/TorchSystem.cs`, for a ship with a module that has `torch`, and ports
of every kind. It is stepped last: it answers the lever in every step, and the rest
goes by the ticks. The formulas and most figures are from the author's notes: energy per
pulse, pellet, exhaust speed, tanks and the relight's cost. The warm-up times and the tap's
100 MW were chosen with them for the game.

The start, on the right control panel, left to right, with the power and the coolant up:

1. FIELD, the nozzle's magnetic field, which keeps the plasma off the bell. 5 seconds.
2. PELLETS, the feed.
3. DRIVERS to WARM, the lasers. 10 seconds. They keep warm for a megawatt.
4. IGNITE, which only arms it.
5. TAP, power from the plasma for the drivers and the ship.

Beside the sequence the panel says the first thing in the way (`TorchHold`), and the drive
page says the same. Then:

- **The lever lights it.** Off zero, five pulses on the banks: half a second, and 1.38 GJ. At
  zero the pulses stop, and the next light costs as much again. The panel counts how many
  the banks behind it hold, 14 when all are full.
- **The lever is the pulse rate**, 10 a second at full, and boost is 15. So it is the heat too.
- **Neon is thrust without heat.** Thrust is rate × pellet × exhaust × √(1 + ratio), the ratio
  neon to pellets by mass: the same energy in a heavier, slower exhaust. AUTO holds
  the full lever at 1 g (`auto_g` in the module), by decision: 22 to one at 700 t, and less as
  she gets lighter. That empties the neon in two or three days of burning, long before the
  pellets. She goes furthest when both run out together, which is 5 to one with full tanks,
  by hand, and 0.5 g. Both of the notes' cruise figures, 3.2 and 0.5 g, are for the 595 t she
  weighs after a climb on the candles. MANUAL goes up to 800, near 6 g, which empties the neon in an hour. The positions of the knob
  `doping_ratio` are the ratios themselves, so − and + turn a knob like any other.
- **The torch leaves 31.5 t of neon**, which the candles land on.
- **The tap** gives 10 MJ a pulse over what the drivers take, 100 MW at full lever, through the
  banks on bus A, which make steady power of pulses. A light is earned back in about 14
  seconds of full lever, and four empty banks in a little over three minutes.
- **Burning without the tap**, the banks drive the lasers, for about 6 seconds. It goes out
  while they still hold two lights, or she would be stranded; at once if they cannot give
  what the rate takes.
- **When it goes out under thrust, the lever comes back to zero before it lights again.** It
  would go on lighting and failing on the banks otherwise. Arming it with the lever forward does
  light it, by choice.
- **Without a field it is refused**, unless OVERRIDE, under a guard, is on: one press opens the
  guard and a second sets it. Then it lights once, and wrecks the bell. It is the one mistake
  that costs more than time, and nothing mends it yet but a new game.

## The candles

`mods/base/Drive/CandleSystem.cs`, for a ship with a module that has `candles`: four small
fusion engines to climb and land on, A to D around the tail. They tick
before the torch, and answer the lever in every step. The formulas are from the author's notes, and
figures are for all four; the times are for feel.

The start, on the right panel's other tab, with a bank behind bus B and CANDLES on in the
power panel:

1. DOORS, the tail doors. 6 seconds.
2. NEON to AUTO.
3. FIELD, a check of the magnets, which are always charged. 3 seconds.
4. HEAT, for each candle: idle density in 10 seconds, on the banks.
5. LIGHT, for each: its fuel opens and it feeds itself. Too soon, the switch goes back to HEAT.
6. LEVER to CANDLES.

Then:

- **A density from 0 to 1 is all there is to a candle**, and the lever sets it, from idle at
  0.08 to full in 3 seconds. Jet power is 83.4 GW × density², thrust √(2 × jet power × neon a
  second): 9.27 MN at 515 kg/s, 1.35 g at 700 t.
- **They cannot burn lower than idle**, by decision. Lit, they always push, 0.025 g for all four,
  and always take neon, 28 kg/s. That is the landing reserve in 19 minutes, and at full in 61
  seconds, so the panel shows how long that lasts and how long the whole tank does. A plasma
  under a density of 0.0515 would go out, which nothing here can bring about.
- **HEAT costs 2.5 GJ for all four**, 1.85 to hold the plasma on the way and 0.64 to fill it, at
  0.43 GW at the most. One side B bank lights all of them. Once lit they need no bus.
- **A hot plasma is held with a tenth of the power**, by decision: from 0.37 GW down to 37 MW
  over 5 seconds, against the notes' formula, which has no such curve. Four full banks hold all
  four at HEAT for some 6 minutes.
- **Heating stops while the banks can still light the torch**, by decision and with no
  override, since lit candles charge nothing. It goes by the emptiest bank behind bus B, at
  0.92 GJ, a third of two lights: the torch wants three banks at once, so two empty ones would
  strand her with the other two full. The switch goes back to OFF, and the panel says BANKS LOW.
  The price is that low banks light no candle for an emergency landing either.
- **Four separate LIGHTs**, by decision, and the pilot's choice. The rule of one at a time came
  of an older figure of 6 GW.
- **The lever works opposite pairs**, by decision: one lit without the one across from it idles,
  and the panel says NO PAIR. Two at full give 0.67 g at 700 t, so she hovers on a pair only
  under some 470 t.
- **One lever, and a knob for which engine it works.** The torch says ON CANDLES while it is
  theirs. Handed back with the lever forward, the torch waits for that to come to zero, so that
  nothing lights by surprise. The candles follow it at once.
- **Neon is their coolant too.** Their heat never touches the lithium: 711 MW × density + 96 ×
  density², which AUTO keeps under 2000 K. Under a density of 0.75 the cooling asks for more
  neon than the thrust does, so they are hottest at part throttle, and cooler at full.
- **Too little neon trips a candle** at 2200 K, and it is started again, by decision. MANUAL is
  how to get there, or an empty tank. At 5 MJ/K each, a guess for feel, that is 5 seconds
  from 2000 K at full without any, and 70 at idle.
- **The doors are an interlock.** Shut, nothing heats, and they do not shut on a hot candle: the
  switch springs back. No override: the torch's stays the one mistake that wrecks something.
- **The D-He3 is not counted.** The whole tank of neon takes some 170 g of it.
- Their nozzles glow, each by its own heat, through a glow at a marker (`docs/renderer.md`).

## Known gaps

- Uneven candles do not turn her: that needs a balance point and an inertia, and so does
  steering by their gimbals. One that idles alone pushes along the axis like the rest. Nor is
  the 10° they are mounted outward taken off the thrust.
- The tail doors are drawn open whatever DOORS says, since the engine moves no part of a model.
- She cannot climb or land on the candles yet: nothing pulls on a flown ship.
- Ports do not see each other's load on a bus's limit: the candles' heaters and the torch's
  lasers can together ask for more than it gives.
- The power panel has two places a bus for breakers, all four taken. A module of a mod's shows
  its breaker on a page of its own. Nor does RESET on the cooling panel light for the trip of any
  heat port but the torch's.
- She begins with every tank full, though the notes spend 108 t of neon on the climb to where
  she is.
- Stripping neon costs no thrust, which the notes put at 2% of the jet at 3 g and 9% at 6 g.
- Nothing tells the pilot or the crew what the g they set does to them.
- The bell does not glow, and there is no plume. The throat shutter is not simulated.
- The tanks' neon and pellets keep cold by themselves, and the balance point does not move.
- The coils' own temperature, quenches, dumping a ring and venting are not simulated. The
  panel shows only the leads'.
- With all four pumps on and the torch out but warm, the banks last an hour or two, not a day.
- The heat is that of the ports alone: the ship's own, the Sun's and what comes up off a planet
  are left out. A hull over its limit suffers nothing.
- The pumps and the pipes modelled in Engineering and the hot bay show none of this.
- `house` and `avionics` are loads and nothing more: a dark bus B costs the ship nothing
  but its redundancy.
- The hookup to a station or another ship waits for docking.
- Only the pilot's seat has the panels. The knobs are the ship's, so a copilot's needs an
  entry in the ship's file alone.
- How the power stands is not saved, as nothing is until step 6.
