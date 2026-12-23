# Mods and .NET, from the engine's side

The game is a C# mod on this engine (`docs/roadmap.md`). The engine starts .NET
in its own process and loads every mod before it opens a window. `docs/modding/`
is the other side of this, for people writing mods.

So far a mod is told when it loads and when the game ends, can write to the log,
and draws pages for the ship's displays. Those are all that has moved to C#.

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
- `ModHost.runtimeconfig.json` asks for .NET 10. Shipping a runtime of our own
  is a packaging job for later; it needs another route through hostfxr, which
  `clr-test` has tried.
- ModHost and Encke.Api go into .NET's default load context. The engine looks
  up one method by name, `Bridge.Bootstrap`; the rest crosses in tables of
  function pointers.
- There is one runtime a process, for good. `Bootstrap` can be called again,
  which only the tests do.

Any mod that fails to load stops the engine with exit code 1: the game is one of
them, so there is nothing to carry on with.

## The client half

A mod has two halves, in two classes. `IMod` is what a server would run too;
`IClientMod` is what the player sees, and a server would never create it. The
loader finds both when the DLL loads and refuses one class that is both.

- `App::init` ends with `ModHost::start_client`, naming the ship's displays, and
  every `IClientMod` is created then, in load order. Pages are registered during
  that call and fixed after it, so stepping through them goes the same way on
  every run.
- Each frame with a flown ship, `ModHost::draw_client` crosses once. .NET draws
  every display's page into a list of commands, and the engine paints the lists
  (`docs/instruments.md`). One crossing for all displays, not one for each line.
- A canvas keeps its commands and text in pinned arrays, which the engine reads
  after the call has returned. They are good until the next frame, and grow to
  what the page needs, after which drawing makes no garbage; a test holds it to
  that.
- `client_reset` puts every display back to its first page between two scenarios.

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

An exception in `OnClientStart` does the same, and one in `OnLoad` too, but there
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
  `test-mods/`, which the game does not read.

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
- A mod without a DLL loads and does nothing, until there is content to add
  (step 4 of the roadmap).
- Nothing is precompiled, so the first frame that draws a page also compiles it.
  `clr-test` has the ReadyToRun settings, for when a hitch shows.
- Only a mod's exception makes a crash report. A crash of the engine itself, in
  C++, leaves the log and nothing else.
