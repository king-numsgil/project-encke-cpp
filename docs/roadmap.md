# Roadmap

Where Encke is going: a hardcore-ish ship sim, played alone or by a few
friends, whose whole game is a C# mod on a native engine. Settled in
discussion on 2026-12-23. The steps at the end say which are built; the other
files in `docs/` describe what exists.

**Decided** is the author's choice or agreement. **Proposed** has not been
discussed, or not far enough to count as settled; confirm it before building
on it. A decision that changes is edited here, with the reason.

## The game

Decided:

- The player hauls, fights, explores and keeps a ship alive. Ships start from
  cold and dark, as in DCS. Rogue System is the main inspiration for ship
  systems.
- It takes the player's time seriously. A session is a few hours, can be
  saved and left at any moment, mid-burn included, and never demands ten.
- Someone starts a universe, invites friends, then saves and quits. Both
  crews aboard one ship and a ship each. No MMO.
- One person can run a small hull. Larger ones want a crew.
- Ship systems are managed in the world, on the ship's displays and controls,
  as far as possible. Menus and settings are what is left for a separate UI.
- No time warp, which a shared clock rules out. The GDD has gameplay for long
  journeys.

The GDD is in the author's notes, outside this repository, and has not been
reconciled with this file. Ask before reading it.

## Engine and game

Decided:

- The game is a mod, as Vintage Story's survival game is, loaded like any
  other and with no access others lack. What the API cannot do, our own game
  finds out first.
- C++ keeps the engine: renderer, terrain, Jolt, assets, input. Mods cannot
  change it.
- Content is JSON, which other mods can add to and patch: ships, parts,
  bindings and terrain graphs. Behaviour is C#.
- Terrain graphs in JSON list their nodes. The engine already loads
  FastNoise2's encoded strings, but nobody can patch one.
- Custom shaders and render passes are left out of the first version of the
  API: each would freeze a part of the renderer.
- Mods are fully trusted. .NET has no sandbox, and auditing a mod is the
  player's business, as in most modded games.
- The game gets a UI layer of its own eventually. It is a project in itself.

Proposed:

- Engine components stay in EnTT. A mod's own components live in C#, keyed by
  entity.
- The API stays explicitly unstable until a second, different ship has been
  built on it.

## The .NET host

Embedding .NET 10 was tried in `F:\Programming\clr-test\clr_host`, outside
this repository. Its `README.md` and `MODDING_PLAN.md` have the reasoning and
the measurements. It runs from clang64 and MinGW GCC binaries. Under
clang-sanitize, a null dereference and an integer division by zero in a mod
come back as .NET exceptions, with ASan's default options.

Decided there, and still standing:

- hostfxr is found and loaded by hand, without nethost. One runtime per
  process, for good.
- One named lookup, `Bootstrap`; everything after crosses in tables of
  function pointers. Its arguments start with a version, a hash of the IDL,
  which covers the tables too.
- `ModHost` loads mods. `Encke.Api` is what mods compile against: the
  wrappers and the double-precision math, laid out as GLM's.
- The wire is internal to `Encke.Api` and generated from one IDL, with size
  and offset checks on both sides. It carries blittable types only and text
  is UTF-8. A struct larger than 8 bytes goes by pointer.
- No exception crosses in either direction. Managed entry points catch
  everything and return a status; native callbacks are `noexcept`.
- Globalization is invariant, so numbers read and print the same on every
  player's machine.
- Versions are semver, checked before anything loads, with every refusal
  reported at once.
- Exit order: mods save, native teardown, `_cexit()`, then .NET's
  `Environment.Exit` with the exit code. Scenarios rely on that code.

Changed since:

- **Reloading is a restart.** No hot reload; at best the menu offers one,
  which can relaunch the process. Load contexts therefore need not be
  collectible, and the plan's rules about what pins a mod no longer apply.
- **Mods may reference each other directly**, the game included, which is a
  regular mod. They load in dependency order. A library is then an ordinary
  mod, not a kind of its own.
- **Each mod has a `mod.json`**: id, name, version, what it depends on, and a
  DLL if it has code. The plan read all of it from the DLL, which a mod of
  JSON alone does not have. The loader checks the two against each other.
- Still one load context per mod, so that two can ship different versions of
  one package.

Watch for:

- EnTT stores a component in pages, so a pool cannot go out as one
  `ReadOnlySpan<T>`: a span per page, or a copy.
- .NET seeds string hashes per process. Anything ordered by them makes a
  scenario's captures differ between runs.
- C# that runs every frame must not allocate, or the collector shows as
  hitches.
- A mod that throws stops the game, while loading or in any frame, with a
  report of all that is known (`docs/mods.md`). Disabling the mod and playing
  on was the first idea, and would hide the fault.
- The CLR has threads of its own. C# is called from the main thread only
  until there is a reason otherwise.

## Multiplayer

Decided: the server is authoritative. Lockstep was wanted and given up, since
it needs every mod to be bit-exact on every machine. Determinism serves the
scenarios. Networking comes last, but nothing before it may assume a single
player:

- A mod has a sim half, called at a fixed step, and a client half, called
  each frame. The sim half has no drawing, input or camera.
- Clients send what the player asks for, as `FlyShip` in `mods/base` does,
  never results. `docs/input.md` plans the same: a command per physics step.
- The API has no "the ship" or "the player"; calls take an id. `Scene::ship`,
  `Scene::pilot_eye` and `PhysicsWorld`'s one character assume a single one,
  and must not show through.
- Objects have stable ids, not `entt::entity`, and content has names such as
  `base:torchship`.
- Sim state is declared as data, for saves first and replication later.

The host's game is the server, so both halves share a process at first. A
dedicated server can wait. Joining checks that mods and data match.

## Ships

Decided:

- Ships are authored hulls that come with their decks laid out. Players do not
  build them, nor put them together deck by deck, which was the first idea: they
  equip and furnish them. A hull may have a **mission deck**, a whole deck that
  can be swapped; which hulls do is decided hull by hull.
- A ship is made of its hull and what is in its **slots**. A slot takes
  **modules** that fit it: a piece of equipment, or a mission deck.
- A ship is a **definition**, a **loadout** and a **state**. Saving writes the state, and
  names for the rest: her loadout, and the module in each slot. She is built from the files
  as they are when she is loaded. Full copies of all three were the first plan. When a player leaves, theirs are written and taken out of the world.
  A rebuy is the same definition and loadout with a fresh state.
- So every object has an owner, and can be saved on its own.
- A system has **states** (off, warming, running, failed), **stats**
  (temperature, feed rate, integrity) and **knobs**. JSON declares them, C#
  gives them behaviour. Components connect through ports: power, coolant,
  propellant, data. Voltages are not simulated.
- Every knob has an id and there is one way to turn it, whoever does: a click,
  a binding, a crewmate, a mod or automation.
- Controls are drawn on the hull's blank panels, as pages are on its displays, and
  touched there: buttons modelled into the mesh would be a cage. What is touched is
  pointed at with the middle of the view or a free cursor, whichever the player is
  using.
- A game begins with the ship cold and dark.
- A player touches only what is at the seat they are in.
- Pages are changed by tabs on the displays themselves. The control panels beside the
  seats were to stay blank; they start the ship instead, each with tabs of its own: the
  pilot's left one her power and cooling, the right one the torch and the candles, so that a
  cold start goes across the cockpit from left to right.
- Panels and systems talk through one bus: panels push changes, the simulation pushes
  updates (`docs/ship-systems.md`).
- Working the power system wrongly costs time and nothing else: its breakers protect the
  banks from the crew.
- A few panels run off cells of their own and are always lit, so that a dark ship can be
  started: the small ones on the front seats' armrests, with switches such as MFD
  power and dome power.
- Systems tick ten times a second, counted in physics steps. What needs the
  physics' rate, the throttle, the RCS and cutting an engine off, keeps it; systems
  only set its limits.
- What a display shows, and how its page is set up, is part of the ship, saved and
  the same for everyone aboard. Each seat has its own.
- Automation is gear: a module allowed to work certain knobs, set up on a
  display, better in higher grades. It is part of the loadout.

Proposed:

- A mission deck needs its own volume, colliders and connection points, with the
  hull closed around it. The torchship has none.
- Furnishing, as opposed to equipment, goes by places in a deck rather than by
  slots. Not thought through.
- For later, maybe: a **house plant** for the Vera Rubin, which carries the 220 kW she
  draws while the torch is out. A small D-He3 reactor from the candles' technology,
  about 250 kW, on bus B and below the main shield. It would end the rule that the
  torch is her only reactor, so the banks would limit only a ship that hides or is
  damaged. Its limits matter more than its output: it takes a bank to start; its spare
  30 kW saves up a relight in some 13 hours, a slow way out for a stranded ship, and is
  no match for the tap at filling banks; and its waste heat is one more thing to put out
  when hiding. The figures are rough.
- For later, maybe, with that or without it: a **breaker for the house load**, 174 of the
  220 kW. Without the house the full banks last four to five days in place of one.

## Orbits

Decided on 2026-12-30:

- Orbits are not Jolt's job. The engine keeps them, in f64. Jolt's double precision is
  for positions only: its velocities are f32, too coarse at orbital speed.
- Everything in space is on a rail: planets, moons, stations, ships and debris. One body
  pulls at a time, the one whose sphere of influence a thing is in, as in KSP.
- Places are kept from the body a thing is about, in one tree: the Sun, the Earth, the Moon
  or a ship, the cockpit, the camera. Drawing starts from the camera's ship. Crossing into
  another sphere only gives a ship a new parent.
- Around a player's ship is a **cube**, 20 km a side, that follows her rail and does not
  turn with her. Jolt simulates what is in it, relative to it. A thing in a cube has
  two speeds: its rail's, and its own relative to the cube's owner.
- Thrust and collisions change the owner's rail, and she stays close to rest in Jolt.
  Everything else in the cube gets the difference between the pull where it is and the
  pull on the owner.
- Outside every cube there is no Jolt. What is there is drawn where its rail puts it.
- Players' ships in range of each other share a cube. It splits farther out than it
  merges, so that it does not flicker.
- The world aboard a ship stays as it is: it gets her acceleration and her collisions
  from outside, and nothing else. Going out on EVA is a move from one world to the other.
- A ship that comes down passes through the Earth unharmed until there are landings.
  There is no game over and no reload.
- The pilot's right display gets an orbit page. The drive page is folded into the
  flight page, on the centre one. Speed is relative to the body.

Later: landing, which needs ground that turns with its planet.

## Failure, repair and loss

Decided:

- Things break for reasons the player can trace: heat, neglect, damage, a bad
  start. Slipspace, unstable by nature, is the exception; see the GDD.
- Some parts wear with use, such as a fusion reactor's activated shielding.
  Their status is on a display, with alerts well in advance.
- Repairs are limited from the seat, done by hand with spares aboard, or need
  a drydock, as shielding does.
- A lost ship is bought back, as in Elite. Insurance covers part of the price,
  50, 75 or 90 %, by who sold the ship and whether premiums were paid. The
  figures are a first idea.
- A free basic ship is always there, so one bad evening does not end a save.

## Leaving and returning

Decided:

- A player who leaves vanishes with what they own. It stays in the save, safe
  and earning nothing.
- Their ship stays while anyone is aboard, and vanishes with the last to
  leave. A countdown on screen was considered and is probably no fun.
- A ship is saved with its position and velocity. On return, a stable orbit is
  checked for and kept, and the ship is nudged clear of anything near.
  Failing that it goes to the nearest safe place.

## Written for people

Decided, and part of every step below: whatever touches C# is documented as
it is written, for a person who has not seen the engine. The author is the
first of them, and means to mod his own game.

A step is not done until:

- everything public in `Encke.Api` has an XML doc comment giving units, frame
  of reference, which half may call it, and what happens on failure;
- the game mod's code is commented as the example others will copy;
- the JSON a step adds has every key described;
- `docs/modding/` has a page on what the step added, with a small working
  example.

The build fails on a public member of `Encke.Api` without a comment (CS1591 as
an error), and the examples in `docs/modding/` are compiled and loaded by the
tests, so they cannot go stale.

## The steps

The order is decided. Each ends on something that can be checked.

### Foundations

1. **.NET in Encke.** Loader, versions, clean exit, an almost empty game mod.
   Done when every scenario captures as before. *Built; see `docs/mods.md`.*
2. **MFD pages in C#.** A small drawing API (text, line, rectangle, arc), not
   ImGui, and the client half of a mod. Done when the flight page matches the
   C++ one. *Built; see `docs/modding/display-pages.md`. The dome's overlay is
   still C++.*
3. **Flight control in C#.** The sim half, commands, ids for players and
   ships; `physics::fly` moves over. Done when `flight.json` still matches.
   *Built; see `docs/mods.md` and `docs/modding/simulation.md`. How another mod
   may fly a ship came with step 5.*
4. **Ships as data.** Definition, loadout and state, in JSON that mods can
   patch. Done when the game mod builds the space scene and no C++ names the
   torchship. *Built; see `docs/modding/patches.md`.*

### The core

5. **Ship systems.** States, stats, knobs and ports, and working the cockpit
   by hand. Power and cooling first. *Built; see `docs/instruments.md` for the panels
   and `docs/ship-systems.md` for the systems.*

   What it came to:
   - displays and pages of each seat's own, tabs, and touching both displays and panels;
   - knobs and gauges, the bus that panels and systems talk through, and switches on the
     armrests, with a guide for mods (`docs/modding/switches.md`);
   - power: four banks and two buses, with the crew deciding what goes on which, started by
     hand from cold and dark;
   - cooling: two loops of lithium, four pumps, and a hull that heats up and glows;
   - the torch: its start, relights paid by the banks, neon, tanks that drain and a ship
     that gets lighter, and the tap that charges the banks;
   - the candles: their start from a single bank, a lever that works them or the torch, and the
     neon that is both their thrust and their coolant.

   And last, planned and decided on 2026-12-29:
   - **Modules that carry their own parts.** The Vera Rubin's one engine slot becomes three,
     for the torch, the candles and the RCS. A module brings its knobs, gauges, glows and
     panel pages, and every figure that depends on it: the torch's heat, and what the banks
     must keep to light it. The hull keeps power, cooling and tanks; slots for banks and
     pumps were considered and left for later. Every slot still has to be filled. *Built.*
   - **Ports**, for power, heat and propellant: a module's file declares what it takes from
     the ship or gives her, and the ship's systems add up what is declared, knowing nobody
     by name. The game's own engines use the same ones. Data needs none, having the bus.
     Ports joined by connections that can be cut were left for damage and repair. *Built;
     see `docs/ship-systems.md`.*
   - **Controls that other mods may work.** A call before the step, in every mod, where the
     game puts what the pilot asks and later mods may change it. So an autopilot is held to
     what a pilot can do, fuel and heat included. Adding a push of one's own, or replacing
     the flight code, was turned down. *Built; see `docs/mods.md`.*
   - **Two example mods** to prove it: a small reactor on bus B, and an autopilot that holds
     prograde and lets go when the pilot moves the stick. *Built; see
     `docs/modding/modules.md` and `docs/modding/autopilot.md`.*

   There is no compatibility layer for patches of the files that are split: the API is
   unstable until a second ship is built on it.
6. **Saves.** At any moment, each ship on its own. Before the cold start,
   since adding them later means going back over every system. *Built; see
   `docs/saves.md` and `docs/modding/saves.md`. Decided on the way: universes with one state
   each, and older saves only as backups; a save whose mod is gone is refused by name; and a
   torch that was burning is loaded out.*
7. **Cold start.** From a dark ship to a lit engine, with failures that can be
   caused and traced. Stop here and judge whether it is fun. *The way from dark to a
   lit torch came with step 5, and so did what trips when it is done wrong. Parts that
   wear and break are left.*

### A place to play

Orbits were moved ahead of life aboard on 2026-12-30, and what was one step,
somewhere to go, is now 8 and 9.

8. **Orbits.** Around the Earth only, designed under Orbits below. Done when a ship
   that coasts comes round after 92 minutes to where the formula says, and
   `flight.json` differs only as explained. In order:
   - the cube, the rails and the clock. *The cube and the ships' rails are built; see
     `docs/physics.md`. Rails for planets and moons, and the clock those need, came with
     the Moon in step 9.*
   - saves, whose ships at rest are put into a circular orbit, and scenarios, which
     hold the orbits unless a step lets them go. *Built, and gravity is on;*
   - the orbit page, and the drive page folded into the flight page. *Built; see
     `docs/instruments.md`.*
9. **Somewhere to go.** The Moon and changing spheres of influence, then a station
   and docking, then the GDD's travel. *The Moon is built, with the Sun in the middle and the
   next crossing on the orbit page; see `docs/physics.md` and `docs/instruments.md`. There is
   no time warp, so a coast to the Moon takes days, and a burn is the way.*
10. **The ship's other screens**, before anyone walks past them. The canvas that pages draw on
    grows into what a screen that is not a cockpit's wants, in C#, on a renderer of our own.
    RmlUi was weighed and left: it would want a Vulkan renderer and a C# side written for it.
    It comes back into question if pages come to need style sheets, text that is edited over
    more than a line, or documents. In order:
    - the 2D renderer, and SDL_ttf for the letters. *Built; see `docs/instruments.md`;*
    - rounded boxes, gradients, images and clipping. *Built; see `docs/modding/display-pages.md`.
      The cockpit's own pages stay square and plain;*
    - layout and scrolling in C#, with a few ready parts, and a choice of fonts that C# can
      measure. *Built; see `docs/modding/layout.md`;*
    - the commons wall as the first of the screens, in the ship's own brand, with room in the
      image for those in view. The brand is **Dark Halo**, by decision: near-black with violet
      and coral, and a bright disc in a halo that can barely be seen, for the dark matter that
      Vera Rubin found the signs of. The guide's lounge page tries it, in Sora. *The wall is lit,
      with a screensaver, a turning galaxy; see `docs/instruments.md`. What it is for, and
      touching it, are to come;*
    - the other decks' screens, which want room in the image by what the player is near.
11. **Life aboard.** Out of the seat, ladders, repairs by hand, automation, EVA.
12. **Reasons to go.** Cargo, money, wear, drydock, rebuy and insurance.
13. **Multiplayer.** Hosting and joining, crews, leaving and returning.

Later: combat, slipspace, planets with terrain, larger ships, a stable public
API.

### To do, tied to no step

- **Keep the sky out of closed hulls.** In the atmosphere, light from the sky and
  the ground is ambient and nothing blocks it, so the Vera Rubin's hot bay glows
  when she is parked. In space the planet's light has a shadow and it does not
  (`docs/renderer.md`, Planetshine). The bay cannot be `indoors`, or the Sun
  would not reach it.

- **What the build for friends still lacks.** `package/package.ps1` makes it
  (README, Packaging). It has not been tried on a machine that never built
  Encke. A CPU without AVX2 stops it without a word: everything is compiled for
  AVX2, so a check would have to run before any of that code does.
- **C# compiled ahead of time**, in that build. The JIT compiles each method as
  it first runs, which can hitch. ReadyToRun for ModHost, Encke.Api and
  `mods/base`, with `--instruction-set:x86-64-v3` as in `clr-test`: precompiled
  code otherwise assumes an older CPU, where the JIT reads the real one. The
  engine needs AVX2 already. `flight.json` must capture the same with it and
  without.

## Risks

- Multiplayer is last, so a sim that quietly reads the client's state would
  not show until then. Proposed: after step 7, the two halves talk only
  through serialised messages, still in one process.
- No step has the menus. The one for universes is ImGui until the UI layer exists.
- The API will change once real gameplay leans on it. That is cheap while the
  game is its only user.

## Open

- What replaces the parked field scene, and when terrain comes back.
- What furnishing a ship is: moving things about by hand, or choosing from what
  fits a place.
