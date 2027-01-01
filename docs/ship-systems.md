# Ship systems

What a ship runs on. So far that is power, cooling, the torch and the candles
(`docs/roadmap.md`, step 5). The knobs and panels it is worked by are in `docs/instruments.md`, and how a mod
reads and sets any of it in `docs/modding/switches.md`.

## The bus

Everything on a ship talks through one bus, by decision: aboard, it is one. `ShipBus` in
Encke.Api has two ends, and each has a copy of every ship's knobs, gauges and
displays (`ShipSignals`).

- **Panels push changes**: `encke:turn_knob`, `encke:show_page` and `encke:scroll_list`, commands that arrive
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
brings all that goes with it: its figures, knobs, gauges, glows, moving parts, plumes, and its page, which becomes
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
- **A power port** has a knob as its breaker, `OFF`, `A`, `B` and `A+B`, by which the crew puts
  it on a bus or on both. On both, it takes from each, and gives to each, by the banks there.
  Without `A+B` it goes on one at a time. One that names a `bus` is wired to that for good, as the pumps are, and its breaker
  is on and off, or left out. The battery feeds none. What a port gives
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
**banks**: four superconducting rings of 5 GJ. The **cells** are a small battery to start by.
There are two buses, A and B, and **the crew decides what goes on which**: every bank and
every load has a selector for it on the panel. The figures are in `ships/vera_rubin.json`; those for the banks and
the 200 kW she draws are from the author's notes.

A start, for example, since the wiring is the crew's:

1. The battery, on the armrest. It lights the panel.
2. Bank 1 to COOL, until its current leads are cold, about 12 seconds; then to A.
3. AVIONICS 1 to A. Now the displays and domes can be lit, and the ship answers her stick, on
   the thrusters. The second set is the spare, for the other bus.
4. Banks 2 and 3 the same way, and TORCH, all to A.
5. Bank 4 to B, which has half the pumps, and the candles with it. The coolant comes before
   the torch lights (both below).

Decided:

- **A mistake costs time, never the ship.** The breakers refuse what would quench a ring,
  so a bank with warm leads trips, and stays off until RESET. A third
  bank at COOL off the cells trips those: every COOL goes to OFF, and stays there until RESET.
- **The battery cools leads and feeds no bus**, by decision. It had a selector like a bank's,
  which had one use, and that is what its switch on the armrest is for. It rests and
  charges while a bank is on a bus, whichever that is, and the panel shows only what is in it,
  and for how long while it gives.
- **No start is impossible.** Cells that ran down stop cooling, and a ring
  charges them again far enough to try. Only four empty rings strand her.
- **The rings pay for their own cold**, 5 kW each, on or off. DRAW on the pages counts that
  with what the buses take, less what the tap and other ports give, by decision: 40 MW taken
  and 100 given is -60 MW. The gauge `power_draw` is what
  she takes alone, and `power_given` the rest. A parked ship runs down, over
  about eleven days.
- The banks begin full, there being no station to charge at. The torch's tap charges those
  on its buses, and no others.
- **Without avionics nothing flies**: the seat's controls and flight assist go through
  them. She coasts and keeps her spin, and lit candles idle. A ship without `power`, such as the torchship,
  needs none.
- **What each bus feeds is up to the crew.** The torch was wired to A and the candles to B,
  with two banks each, which took the author's own choice as a player for a rule: a lost bus
  A was then a lost torch. Now everything moves over but the pumps and heaters, which stay
  split, so that a lost bus still costs something. All loads start OFF.
- **Nothing joins the buses.** A tie went with the fixed wiring, and was in the way of the
  loads to come. The battery as a bridge between them was considered and left out: it gives
  5 kW, and a bridge has to carry a gigawatt or have a limit to explain. So one bank cannot run
  all the pumps.
- **The drives can be on both buses at once**, by decision, with a box to check for each, and
  avionics on one. A drive on both does not join them: it takes from each bank alike, and a
  bus that is lost leaves it the other. So the torch lights on two banks a side, and its tap
  charges both. What a full side does not take is lost, and does not go to the other.
- **A bank goes from one bus to the other at once**, its leads being cold.
- **A ring gives a gigawatt and no more**, by its leads. The torch's drivers want 2.76 GW
  to light, ten pulses a second of 276 MJ: three rings on its buses, and still
  possible with a ring lost. Lit, its tap feeds its own drivers, and it burns on for as long
  as a bank feeds its bus, whichever it is moved to.
- The panel has rows for the **fold and slipspace drives**, greyed out and marked WIP, to
  settle the layout. They fill it.

SPARE on the panel is what all the banks hold over the relight reserve, without which the
torch cannot be lit. Each bus has a time of its own: how long its banks last at what they
give now, until they are empty. It says NO LIMIT while they
lose nothing. One time for all the banks was tried, and misled as soon as one bus charged
and the other did not. The panel says BATTERY for the cells, as
the switch on the armrest does.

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
3. LASERS, the knob `drivers`, to WARM. 10 seconds. They keep warm for a megawatt.
4. IGNITE, which only arms it.
5. TAP, power from the plasma for the drivers and the ship.

Beside the sequence the panel says the first thing in the way (`TorchHold`), and the drive
page says the same. Then:

- **The lever lights it.** Off zero, five pulses on the banks: half a second, and 1.38 GJ. At
  zero the pulses stop, and the next light costs as much again. The gauge `torch_lights`
  counts how many the banks behind it hold, 14 when all are full. The panel showed it under
  IGNITE and no longer does, by decision: nobody could tell what it counted.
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
  banks on its bus, which make steady power of pulses. A light is earned back in about 14
  seconds of full lever, and four empty banks in a little over three minutes.
- **Burning without the tap**, the banks drive the lasers, for about 4 seconds on three of them. It goes out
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

The start, on the right panel's other tab, with CANDLES in the power panel
on a bus that has a bank:

1. MAGNETS, a check of those, which are always charged. 3 seconds.
2. HEAT, for each candle: idle density in 10 seconds, on the banks.
3. DOORS, the tail doors. 6 seconds.
4. NEON to AUTO.
5. LIGHT, for each: its fuel opens and it feeds itself. Too soon, the switch goes back to HEAT.
6. LEVER to CANDLES, on the left armrest, beside the throttle.

The doors and the neon can as well come first: only LIGHT waits for them.

Then:

- **A density from 0 to 1 is all there is to a candle**, and the lever sets it, from idle at
  0.08 to full in 3 seconds. Jet power is 83.4 GW × density², thrust √(2 × jet power × neon a
  second): 9.27 MN at 515 kg/s, 1.35 g at 700 t.
- **They cannot burn lower than idle**, by decision. Lit, they always push, 0.025 g for all four,
  and always take neon, 28 kg/s. That is the landing reserve in 19 minutes, and at full in 61
  seconds, so the panel shows how long that lasts and how long the whole tank does. A plasma
  under a density of 0.0515 would go out, which nothing here can bring about.
- **They are heated behind shut doors**, by decision, for a reentry, which wants those shut.
  Until it is lit a candle takes no neon and pushes nothing, so waiting costs the banks alone.
- **HOT is under fusion temperature**: the plasma is formed and warm, and LIGHT is the final
  push. It has the density of a lit candle at idle, so at fusion temperature all four would
  make 667 MW (104.3 GW × 0.08²) with no neon to cool them, and the doors maybe shut. This is
  what the stage means, and changes nothing in the code: LIGHT is still instant and free.
- **LIGHT back to HEAT puts one out and keeps it hot**, on the least power from the start. It
  lights again at once, and the doors can shut on it.
- **HEAT costs 2.5 GJ for all four**, 1.85 to hold the plasma on the way and 0.64 to fill it, at
  0.43 GW at the most. One bank lights all of them. Once lit they need no bus.
- **A hot plasma is held with a tenth of the power**, by decision: from 0.37 GW down to 37 MW
  over 5 seconds, against the notes' formula, which has no such curve. Four full banks hold all
  four at HEAT for some 6 minutes.
- **Heating stops while the banks can still light the torch**, by decision and with no
  override, since lit candles charge nothing. It goes by the emptiest bank on their bus, at
  0.92 GJ, a third of two lights: the torch wants three banks at once, so two empty ones would
  strand her with the other two full. The switch goes back to OFF, and the panel says BANKS LOW.
  The price is that low banks light no candle for an emergency landing either.
- **Four separate LIGHTs**, by decision, and the pilot's choice. The rule of one at a time came
  of an older figure of 6 GW.
- **The lever works opposite pairs**, by decision: one lit without the one across from it idles,
  and the panel says which it needs, such as NEEDS C. Two at full give 0.67 g at 700 t, so she hovers on a pair only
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
- **The doors are an interlock.** Shut, nothing lights, and they do not shut on a lit candle: the
  switch springs back. No override: the torch's stays the one mistake that wrecks something.
- **The D-He3 is not counted.** The whole tank of neon takes some 170 g of it.
- Their nozzles glow, each by its own heat, through a glow at a marker (`docs/renderer.md`).

- The tail doors move every step and not by the ticks, since they are seen to. They lift in the
  first third of the way and turn in the rest.

## What moves

`mods/base/Hull`. An **actuator**, in the ship's file, is a switch, a gauge from 0 to 1 and the
seconds between: the legs, the fins and the pilot's seat. `moves` in the same file says which
parts of her models go by a gauge, an actuator's or any other, and how far
(`docs/scene-and-assets.md` has the engine's half).

- They go by the step, since ten times a second would be seen.
- **A gauge is all the state there is**, and a save has every gauge, so an actuator writes down
  nothing of its own.
- The legs and the fins run off the avionics and stop where they are without. LEGS and FINS are
  on the left control panel's third tab, HULL. In space she begins with both stowed.
- **The seat leans back by a switch**, by decision, on the right armrest: SEAT, to -64°, without
  power. The dome and the pilot's eyes go along, so every switch stays where it was to reach for.
- The stick and the throttle stand as `SimShip.Controls` does, so an autopilot moves them too,
  and with the avionics dark the hand still does. They are the gauges `stick_pitch`, `stick_roll`
  and `throttle_lever` of every ship that flies.

## Known gaps

- Uneven candles do not turn her: that needs a balance point and an inertia, and so does
  steering by their gimbals. One that idles alone pushes along the axis like the rest. Nor is
  the 10° they are mounted outward taken off the thrust.
- What the heaters leave in a candle's structure is not counted, so one kept at HEAT reads no
  warmer than the ship.
- What moves on the hull collides as if it were out, and nothing stops a landing on stowed legs or
  a burn past them. Nothing shakes, bends or breaks.
- Of her joints only the legs, the fins, the tail doors and the pilot's couch, dome, stick and
  throttle are driven. The copilot's seat stays upright.
- She cannot climb or land on the candles yet: nothing pulls on a flown ship.
- Ports do not see each other's load on a bus's limit: the candles' heaters and the torch's
  lasers can together ask for more than it gives.
- The power panel has six rows for loads, all taken. A module of a mod's shows
  its breaker on a page of its own. Nor does RESET on the cooling panel light for the trip of any
  heat port but the torch's.
- She begins with every tank full, though the notes spend 108 t of neon on the climb to where
  she is.
- Stripping neon costs no thrust, which the notes put at 2% of the jet at 3 g and 9% at 6 g.
- Nothing tells the pilot or the crew what the g they set does to them.
- The throat shutter is not simulated. The bell's heat is for its glow alone, and a wrecked one
  looks whole.
- The tanks' neon and pellets keep cold by themselves, and the balance point does not move.
- The coils' own temperature, quenches, dumping a ring and venting are not simulated. The
  panel shows only the leads'.
- With all four pumps on and the torch out but warm, the banks last an hour or two, not a day.
- The heat is that of the ports alone: the ship's own, the Sun's and what comes up off a planet
  are left out. A hull over its limit suffers nothing.
- The pumps and the pipes modelled in Engineering and the hot bay show none of this.
- `house` and `avionics` are loads and nothing more: a dark bus costs the ship its half of the
  pumps and what is on it, and nothing else.
- The hookup to a station or another ship waits for docking.
- Only the pilot's seat has the panels. The knobs are the ship's, so a copilot's needs an
  entry in the ship's file alone.

## Saving

Every system has a `State` record with what a tick starts from and does not work out again,
and `FlyingShip` writes and restores them all (`docs/saves.md`). A new field that a tick
carries over goes in there too: `ShipSaveTests` saves a ship at each stage of her start and
checks that she runs on like one that never was. The torch is loaded out and waits for the
lever at zero. Lit candles stay lit. Flight assist is a switch of the ship's, which the
simulation keeps and the pilot's client asks to have thrown.
