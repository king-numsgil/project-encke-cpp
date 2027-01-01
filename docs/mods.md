# Mods and .NET, from the engine's side

The game is a C# mod on this engine (`docs/roadmap.md`). The engine starts .NET
in its own process and loads every mod before it opens a window. `docs/modding/`
is the other side of this, for people writing mods.

So far these have moved to C#: what is in the world as a game begins, ships
included; the ship's display pages; and flying a ship, from the pilot's controls
and who may use them to what the engines do about it.

| Path | Has |
| --- | --- |
| `src/mods/dotnet` | finding hostfxr and starting .NET |
| `src/mods/mod_host` | `ModHost`: the engine's end of the boundary, owned by `main` |
| `managed/wire.json` | the boundary's description |
| `managed/WireGen/` | writes both sides of the boundary from it |
| `managed/Encke.Api/` | what mods compile against, and, internal, the calls into the engine |
| `managed/ModHost/` | finds, checks, orders and loads mods; .NET's end of the boundary |
| `managed/Tests/` | xUnit tests of what C# decides without the engine |
| `managed/build.proj` | builds all of it, and every mod |
| `managed/Encke.Mod.props` | what every mod's project needs |
| `mods/base/` | the game |
| `tests/mods/` | Catch2 tests over the real runtime, and the mods they load |

## Starting

`main` loads the config, then the mods, then makes the `App`: a mistake in a mod
stops the run before a window opens. `--headless`, `--sweep` and `--input-probe`
never start .NET.

- hostfxr.dll is found by hand, in nethost's order: `DOTNET_ROOT_X64`,
  `DOTNET_ROOT`, the installer's registry key, Program Files. The newest one
  starts any runtime installed. Nothing of .NET's is linked.
- `ModHost.runtimeconfig.json` asks for .NET 10. A package brings its own, in
  `dotnet/` beside the executable, laid out as an installation is (`host/fxr`
  and `shared/Microsoft.NETCore.App`). A packaged build looks there first, so
  it goes through hostfxr like any other and nobody has to install .NET.
- ModHost and Encke.Api go into .NET's default load context. The engine looks
  up one method by name, `Bridge.Bootstrap`; the rest crosses in tables of
  function pointers.
- There is one runtime a process, for good. `Bootstrap` can be called again,
  which only the tests do.

Any mod that fails to load stops the engine with exit code 1: the game is one of
them, so there is nothing to carry on with.

## A mod's three classes

| Class | Lives | Has |
| --- | --- | --- |
| `IMod` | from start to end, one object | what outlasts a game |
| `ISimMod` | for one game | the rules and their state; a server runs it |
| `IClientMod` | for one game | the player's input and displays; a server never creates it |

The loader finds them when the DLL loads, and refuses a class that is two of them.
`Game::start` begins a game: `start_sim`, then `start_client`, each creating new
objects in load order. It runs at startup, between two scenarios, and for every universe
that is begun or loaded, so a mod carries nothing over unless it is static. For a load,
`read_save` comes first and `start_sim` goes on from what it read (`docs/saves.md`).

## The world

During `start_sim`, and only then, the simulation halves put stars, bodies and ships
in the world, through `SimContext.World`. `SimWorld` checks what it is given and calls
`EngineApi`'s `add_*`; those reach the `mods::World` that `start_sim` was passed,
`GameWorld` in `src/game/game_world.cpp`, which fills in `Scene`.

- `Scene::begin_game` first takes away what the last game added, models' nodes and
  all. The models stay loaded. It destroys the newest entity first, since EnTT gives
  entities out again in the reverse of that order: the next game's shapes then
  reach the physics in the order the first's did, and a scenario captures the same
  second as alone.
- The field has its ground, props, Moon and Sun from C++ and gets only its ship from
  the game, which asks `World.OnGround` where to stand it. Space starts empty.
- The first ship of the player at this computer is `Scene::ship`. Its view domes'
  sensor is the scene's, and the camera starts at its pilot's eyes.
- What a ship or a scene looks like in JSON is the game's own business, in
  `mods/base/Shipbuilding` and `mods/base/World`. The engine and Encke.Api know
  models, masses and poses.

## Files and patches

`ModContext.ReadJson` and `FindFile` take a file's name, the mod's own or another's
with its id before it. `ContentFiles` resolves them and refuses anything outside a
mod's folder. JSON is strict: a missing, unknown or repeated key is an error.

`ContentPatches` applies every mod's `patches/` once, before any mod's code runs, so
that all mistakes are told with those of the `mod.json` files and the game does not
start. The order is the load order, then the file name. It works on documents in
memory; no file is written.

- The operations are three of RFC 6902's. `test`, `move` and `copy` were left out:
  a patch that does not fit is an error already.
- A mod may only patch mods in its `dependencies`, or whether the target is there
  would depend on what else is installed.

## A frame

`Game` (`src/game`) has the engine's end: the scene, its assets, the ground, the physics and
the mods, without a window. `App` puts the window, the picture and the player round it, and
the tests in `tests/game` play it bare (`PlayedGame`). In a frame's order:

1. `Game::take_input` hands every action's value to the client halves, by its place
   in the map. C# finds places by name, in `InputActions`, and is told the names
   again when the bindings change. The client halves answer with commands.
2. Before each physics step, `PhysicsWorld` calls `Game::step_ships` with
   every flown ship, in the order they step in. .NET delivers the commands that
   wait, has every mod's simulation half see to the controls, steps them all, and
   writes each ship's acceleration and spin back. A frame may have no step, or several.
3. `instruments::Pages` has the pages drawn, into lists of commands. Only `App` goes on to
   paint them.

That is one crossing for the input, one for each step and one for the pages,
whatever there is of ships, commands and displays.

- **Commands** are the only way from the client half to the simulation half
  (`Commands.cs`). A mod names each and gives it a struct without references, so
  that a network can carry it later; for now they wait in a list. They keep the
  order sent across all kinds, and the engine says which player sent them.
- **Ids.** `SimWorld` numbers a game's ships from 1, and `ShipFlight::id` keeps it;
  the player's is 1.
  C# never sees an `entt::entity`.
- **The seat** is the simulation's: `Helm` in `mods/base` takes controls from the
  player in it alone. X, which the engine handles, only changes what
  `ClientInput.in_seat` says, and the game's client half turns that into commands.
- **One mod flies a ship, and any may work its controls.** `SimShip.Fly` throws the second
  time in a step. `ISimMod.OnControls` runs in every mod before any mod's `OnStep`, so that
  the game, which loads first, puts the pilot's controls in `SimShip.Controls` and still
  flies by what a later mod made of them, in the same step. By decision a mod asks what a
  pilot can ask, and cannot add a push of its own: fuel, heat and avionics hold for it too.
  Set outside `OnControls`, the controls throw, since that could be too late to count.
- If a mod throws in a step, none of that step's decisions are used, and the ships
  coast through what is left of the frame.

## The client half

- `start_client` names the ship the player is aboard and those of its displays that
  the engine draws. Pages are registered during that call and fixed after it, so
  stepping through them goes the same way on every run. Then every ship's displays
  are checked: one that starts with a page no mod has stops the game.
- Fonts are opened during that call, through `EngineApi.add_font`, by the `mods::Fonts` that
  `ModHost::set_fonts` was given, which `Game` has. They outlive the game that asked for them.
- Pictures for pages are named during that call too, through `EngineApi.add_image`, and the
  engine loads them (`docs/instruments.md`). Another game starts its own list, over the
  textures that are loaded already.
- What a display shows, how a ship's knobs stand and what its gauges read are the
  simulation's. The client half has a copy, kept by updates over the ship's bus
  (`docs/ship-systems.md`). The commands that ask for a change are the API's own, under
  the id `encke`, which no mod can have.
- Each frame with a flown ship, `ModHost::draw_client` crosses once. .NET draws
  every display's page into a list of commands, and the engine paints the lists
  (`docs/instruments.md`). One crossing for all displays, not one for each line.
- A canvas keeps its commands and text in pinned arrays, which the engine reads
  after the call has returned. They are good until the next frame, and grow to
  what the page needs, after which drawing makes no garbage; a test holds it to
  that.

## When a mod throws

The game stops, by choice: a fault that only disabled a page would go unnoticed.
It stops in order, with exit code 1, and tells all it can:

- `FaultReport` in ModHost writes what .NET knows: the exception with its causes,
  stacks, source lines and `Data`; the mod, the page and the display; the ship's
  readings; what the page had drawn; every mod's version; the runtime.
- It goes to the log, and through `EngineApi.fault` to the engine, which adds its
  own state (`App::describe_state`: the scene, the scenario's step, the camera as a
  scenario step, the ship, the GPU) and the last 400 lines of the log.
- `write_crash_report` puts it all in `crash-<date>-<time>.txt`: in
  `%APPDATA%\encke\crashes`, or beside the captures under a scenario.
- Outside a scenario a message box says so and where, once the window has gone.

A mistake in a ship's displays that only the engine can see, such as a screen that
its model does not have, stops the game the same way (`Game::stop_for_mistake`).

An exception in any call of the two halves does the same, commands' handlers
included, with the ships in the step. One in `OnLoad` does too, but there
is no engine yet to describe, and under a scenario it goes to the log alone. One
in `OnShutdown` is only logged, since the game is ending anyway. A mistake in a
`mod.json` is no exception: the log says what it is, and the report holds the
log.

## Ending

.NET cannot be shut down from outside. Its own shutdown, where `ProcessExit`
handlers run and traces are finished, happens only if .NET ends the process. So
`main` does not return:

1. `ModHost::shutdown` tells the mods, dependents first, while the engine is
   still up.
2. The `App` is destroyed.
3. `_cexit()` runs what returning from `main` would have: static destructors,
   `atexit` handlers, flushing. It does not end the process.
4. `ManagedApi.exit` ends it with `Environment.Exit` and the exit code, which
   scenarios rely on.

A mod that throws in step 1 is logged, the rest are still told, and the exit
code is 1.

## The boundary

`managed/wire.json` describes it, and WireGen writes
`src/mods/wire.generated.hpp` and `managed/Encke.Api/Wire.generated.cs` when it
changes. Both are committed: an IDE has them without a build, and a change to
the boundary shows in a diff. Never edit them.

- **Types** are `bool`, `i8` to `u64`, `f32`, `f64`, `utf8` (`char` in C++,
  `byte` in C#), and the file's own enums, structs and tables. `T*` and
  `T const*` point to one. Structs cross by pointer only.
- **Tables** are structs of function pointers that one side fills in for the
  other. Everything needs a `doc`, which becomes a comment on both sides.
- **The version** is a hash of the description without its comments.
  `Bootstrap` compares it before it reads anything else, so an engine and a
  ModHost from different builds refuse each other by name. The generated layout
  checks, `static_assert` in C++ and `WireLayout.Check` in C#, cover the other
  mistake: a compiler laying a type out otherwise than WireGen thinks.
- **Text** is UTF-8 with a length, not terminated.
- **No exception crosses.** The engine's functions are `noexcept`, which the
  table's types demand. Every `[UnmanagedCallersOnly]` method catches
  everything and returns a status. Letting one out would end the process
  without a word.
- `[assembly: DisableRuntimeMarshalling]` is on both assemblies that touch the
  wire. Without it a `bool` is passed as four bytes.

To add a call: describe it in `wire.json`, build, fill the new pointer in
(`engine_api()` in `mod_host.cpp`, or `Bootstrap` in `Bridge.cs`), and wrap it in
`Encke.Api` for mods to use. Mods never see the wire.

## Loading

`ModCatalog` reads every `mod.json` and DLL without running any of it, so every
mistake is reported in one go: a bad file, a missing or too old dependency, a
circle, a DLL that disagrees with its `mod.json`, two mods with one assembly
name. `LoadedMods` then loads them, each after what it depends on and otherwise
by id, which makes the order the same on every machine.

- Each mod has an `AssemblyLoadContext` of its own, so two can bring different
  versions of a NuGet package. It is handed Encke.Api and the assemblies of the
  mods it depends on, never copies: a type is its assembly as loaded, so a
  second copy's types would fit nobody else's.
- Contexts are not collectible. Reloading a mod is a restart.
- A mod's DLL is locked while the game runs, as `encke.exe` is.
- Folder and id must match, and the version is read from `mod.json` into the
  DLL by `Encke.Mod.props`, so neither is written twice.

## Building

CMake runs WireGen when the boundary changes, and `dotnet build
managed/build.proj` when any C#, project or mod file does. It lands beside the
executable in `managed/` and `mods/`, intermediate files included under
`obj/`, so presets share nothing. Open `managed/encke.slnx` in an IDE; what it
builds goes to `bin/` beside each project, which the game does not read.

- Mods are found by their folders, by every build. One deleted from `mods/` is
  deleted from the build too. `cmake/list_files.cmake` does the looking,
  instead of `file(GLOB CONFIGURE_DEPENDS)`, which would configure again for
  each new C# file, `vcpkg install` and all.
- A public member of Encke.Api without a doc comment fails the build (CS1591).
- The guides' examples and the tests' mods are built with everything else, into
  `test-mods/`, which the game does not read. The examples that depend on `base`
  have a set of their own, `test-mods/game`, with a copy of the game in it. A new one of
  those needs a line for its files in `managed/build.proj`. A scenario loads a set with
  the setting `"mods": "game"`, to capture an example.
- Models under a mod's `models/` are hard links to the source tree where the drive
  allows, not copies. Do not edit them in the build folder.
- On Windows `Ships/` and `ships/` are one folder, so a mod's C# folders must not
  differ from its data's by case alone.

## Things to know

- .NET turns a null dereference in C# from an access violation into an
  exception, and does so under AddressSanitizer as well; `mod_host_test` checks
  it.
- .NET has threads of its own: the garbage collector's, the JIT's, the
  finalizer's. None of them touches the engine, and the engine calls C# from
  the main thread only.
- `string.GetHashCode` differs from run to run. Nothing whose order can reach a
  capture may come from a `HashSet` or a `Dictionary` that has had items
  removed; use a sorted collection, as `ModCatalog` does.
- Globalization is invariant: numbers read and print the same everywhere, and
  creating a named culture throws.
- The log cuts a line at 1024 bytes, so `Engine.Log` sends a message of several
  lines as several.

## Known gaps

- Windows only: the registry, `LoadLibraryW` and UTF-16 paths are in
  `dotnet.cpp`, and `_cexit` in `mod_host.cpp`.
- Mods load from beside the executable only. A player's own folder comes later,
  and scenarios will ignore it.
- Ships come at the start of a game only, new or loaded, and none can go. Another
  ship's displays stay dark, and its view domes show what the player's do.
- Nothing is precompiled, so whatever first runs in a frame is also compiled in
  it. `docs/roadmap.md` has it among the things to do.
- Only a mod's exception makes a crash report. A crash of the engine itself, in
  C++, leaves the log and nothing else.
