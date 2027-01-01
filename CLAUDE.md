# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Writing style — hard rule

Applies to everything: terminal replies, commit messages, code comments, docs.
Breaking it is a defect, not a style preference. The author has context this
file does not capture; writing that pads, hedges or flatters wastes their time.

Banned outright:

- Sycophantic openers. "You're right", "Great question", "Good catch", "Fair",
  "Exactly", "That's a great point". Answer the question.
- Self-flagellation. "I should have", "I under-weighted that", "my mistake",
  "apologies for". State the correction in a clause and continue.
- "Worth noting", "worth flagging", "it's worth", "note that". If it were not
  worth saying it would not be in the message. Say it.
- "Let me ..." narrating a tool call before making it. Make the call.
- Unsolicited closing offers. "Want me to ...?", "Let me know if ...", "Happy
  to ...". Ask only when actually blocked. Otherwise stop talking.
- Recapping work the output above already shows.
- "Not just X, but Y". "It's not X — it's Y". "X isn't the point, Y is."
- Intensifiers used as filler: genuinely, truly, actually, really,
  deliberately, concretely, importantly, fundamentally, simply.
- "Here's the thing", "The thing is", "That's the thing that".
- Essay-slop vocabulary: robust, comprehensive, seamless, leverage, delve,
  crucial, vital, landscape, realm, testament to, dive into, unpack.
- Rule-of-three triads when two items or four would be honest.
- Announcing structure: "Two things:", "A few notes:", "Three takeaways".
- **Measured performance numbers in this file or in `docs/`.** No fps, no
  timings, no throughput comparisons. This machine has heavy run-to-run
  variance and is in use while Claude works, so any figure recorded is a lie
  by the time it is read. Say what is fast or slow and why; measure in the
  moment when it matters. Deterministic facts — `sizeof`, alignment, colour
  values, versions — are not this and belong here.

Constrained, not banned:

- Em dashes: one per paragraph at most. A full stop usually works better.
- Bold: real emphasis on a phrase, never a label opening every bullet.
- Tables: data with actual columns. Not two items with one property each.
- Headers: only when the reader will skip between sections. A short answer has
  none.
- Bullets: prose is the default. Bullets are for things that enumerate.

What to do instead: lead with the answer. Give the evidence that supports it.
Say what is uncertain once, plainly, without hedging twice. Match the length to
the question — a yes/no question can take a one-line answer. Swearing is fine.

## Project state

This is the **second** Encke. The first was built on a custom TypeScript-to-
native compiler; this one is C++. Design decisions carried over from v1 will not
be visible in this repository's code or history, so ask rather than infer intent.

`encke` is a Vulkan renderer and the start of a space sim: clustered deferred
shading with cascaded and spot shadows, a physically based atmosphere, TAA,
auto-exposure; an Earth-sized planet of procedural terrain, meshed with
Surface Nets in a camera-following octree and geomorphed between LODs; Jolt
physics on the terrain, with a walking character and ships that carry their
own physics space aboard; glTF models through fastgltf; a Dear ImGui overlay.
The test scene is a floor flattened into the ground 930 km from the north
pole, with props, lamps, the Khronos helmet on a table, and the torchship
standing on its tail beside the field. That scene and its terrain are parked
behind `--scene field`; the engine starts in `--scene space`, the Vera Rubin
in orbit 400 km over a plain sphere of an Earth, flown from its seat. She is to
replace the torchship, a prototype. The game's mod puts the ships in both, and
everything else in space.
Scenarios get the field unless they set `"scene": "space"`.

## Where the detail lives

Each subsystem's design, reasoning and known gaps are in `docs/`. **Read the
matching file before changing a subsystem**, and keep it current when the
design changes: a new decision, a gap closed or found.

| File | Covers |
| --- | --- |
| `docs/renderer.md` | the passes, geometry pool and indirect draws, glows, plumes, stars, frames in flight, staging, colour and the UI fork, clustering, debug views and drawing, shadows, atmosphere, exposure, TAA, shaders, bindless |
| `docs/terrain.md` | noise and its bit-exactness, the FastNoise2 port, the example planet, the octree, geomorph and seams, modifiers, ground materials, surface maps and impostors |
| `docs/physics.md` | stepping, determinism, terrain collision, static colliders, ship spaces, flying a ship, the walking character, camera control |
| `docs/scene-and-assets.md` | the registry and the extract, transforms, assets and streaming, textures and UVs, glTF, parts that move, the test scene |
| `docs/input.md` | joysticks and the HOTAS, the probe, the device monitor and its JSONL log, the action layer: controls, bindings, modifiers, triggers, contexts, layered binding files; the bindings editor |
| `docs/instruments.md` | the ship's displays and the dome's overlay: where to change what, pages, knobs, panels and touch, the shared image, the star angles, the marker arrows |
| `docs/ship-systems.md` | the bus that a ship's panels and systems talk through, gauges; what a module brings, and its ports; power: banks, buses, the start, what trips; cooling: loops, pumps, the hull's heat; the torch: its start, neon, tanks, the tap; the candles: their start, the lever, neon as coolant; actuators: legs, fins, the seat |
| `docs/profiling.md` | where a terrain cold start's time goes and how to measure it: the settle log, `--headless`, `--sweep`; job counts per LOD; what was done, what was ruled out, what is open |
| `docs/dependencies.md` | mimalloc and why it is built as it is, Jolt's build, glaze, ImGui, volk, and the rest's traps |
| `docs/mods.md` | .NET in the engine: starting and ending it, the boundary and its generator, loading mods, building the C# |
| `docs/saves.md` | universes: what is in a save, loading, files and backups, when it saves, the menu |
| `docs/modding/` | the guides for people writing mods; their `examples/` are built and loaded by the tests |
| `docs/next-ship.md` | a wishlist for the ship after the torchship prototype: proposals, not decisions |
| `docs/roadmap.md` | what is planned, not built: the game as a C# mod, the .NET host, ships, saves, multiplayer; decisions and the steps in order. Read it before designing a gameplay feature |

```
src/
  main.cpp            entry point; reads the options and the config, runs App
  app.{hpp,cpp}       composition root: owns everything, runs the frame loop;
                      app_{input,movement,ui,scenario,saves,crash}.cpp have the rest by subject
  game/               Game, all of it that needs no window: the scene, assets, ground, physics
                      and mods, a frame of them at a time. App draws it, tests/game plays it
  config/             tuning values from assets/config/*.json, read once at startup;
                      *_sizes.hpp, the capacities, which stay constexpr
  core/               pch, types prelude, log, the crash report, the allocator hook, ASan options
  platform/           window and events (SDL3), cpu topology, thread priority/names, worker pool,
                      joysticks, their JSONL log and the probe (--input-probe), the frame limiter
  vulkan/             context, device, VMA allocator, bindless set, buffers, images, textures,
                      staging arena, swapchain, timestamps
  input/              the action layer: controls, modifiers, triggers, binding layers, the
                      compiled map, the input system, SDL events as control events
  ui/                 ImGui layer, the forked ImGui Vulkan backend, stats and image windows;
                      paint/, our own 2D renderer, and SDL_ttf's letters for it;
                      instruments/, the dome's overlay, and the displays, whose pages
                      are C#, in mods/base/Pages
  world/              Transform and WorldTransform; Star, Body, Atmosphere
  assets/             handles, AssetManager, the asset worker, Model
  render/             camera, fly and walk cameras, scene (scene_*.cpp: each scene's builder),
                      components, extract, debug lines, materials, glTF, pixels, meshes,
                      geometry pool, gpu types, pipelines, the renderer (renderer_*.cpp) and
                      its shadow pass, atmosphere pass and asset streamer
  mods/               .NET in the process, and ModHost, the engine's end of the boundary
  physics/            components (RigidBody, StaticCollider, ShipSpace, ShipShape), PhysicsWorld
                      and what it is made of (docs/physics.md)
  scenario/           scenario files, and the runner that steps through them
  terrain/            noise, macro field, terrain field, modifiers, Surface Nets, ground,
                      surface maps, chunk grid and meshes, octree (octree*.cpp), benchmark
                      (--headless, --sweep)
managed/              C#: Encke.Api, what mods compile against; ModHost, which loads them;
                      wire.json and WireGen, the boundary; Tests (xUnit)
mods/base/            the game, a mod like any other: its C#, and its data in ships/, modules/,
                      loadouts/, scenes/, fonts/, images/ and models/
shaders/              Slang: one file per pass family; lib/ holds what several share
tests/                Catch2, mirroring src/; game/ plays the whole game without a window
scenarios/            scenario files, tracked; compare.ps1; out/ and reference/ gitignored
docs/                 subsystem design; see above
package/              package.ps1, which zips a build for players (`package` preset, ENCKE_PACKAGED;
                      README, Packaging), and the readme in it
ports/                vcpkg overlay ports: fastnoise2 (three patches), joltphysics
assets/               textures/ (ambientCG), models/, input/ (default bindings);
                      config/ (tuning values); binaries in Git LFS
cache/                baked surface maps, gitignored; `encke --clear-cache` empties it
```

**Includes are always full paths from `src/`** — `#include "vulkan/device.hpp"`,
never `"device.hpp"`, even between files in the same directory. Headers sit
beside their `.cpp`; there is no `include/` tree.

`App`'s members are declared window-first so they destruct in reverse: UI,
renderer, swapchain, device, instance, window. `~App` calls `wait_idle()`
first, and every `shutdown()` checks its handle, so a partially constructed
`App` tears down correctly.

Asset binaries under `assets/` and `mods/` (`.png`, `.jpg`, `.bin`, `.glb`, `.ktx2`) go
through Git LFS; history before that commit holds the JPGs and the helmet as
plain blobs and was not rewritten.

## Rules that break silently

Each of these has cost a debugging session. They fail without an error.

- World space is f64; the GPU only sees view space. Every world -> view
  transform is composed in f64 on the CPU, which cancels the large
  translations, and only the small result is narrowed. Lights and shadow
  maps likewise. A shader that receives a world-space position is a bug. The
  planet's pole is at (1e6, 2.5e5, -7e5) on purpose; set `kWorldOrigin` in
  `render/scene_build.hpp` to zero and the field's render must not change, nor
  space's if the Sun's `at` is moved in `mods/base/scenes/space.json`.
- In space a `Transform` is from the body its parent names, and a `WorldTransform`
  from the player's ship, which is the scene's middle: it is good for one frame.
  Compose with `Scene::compose`, never with a bare `propagate_transforms`
  (`docs/scene-and-assets.md`).
- Depth is reversed-Z on `D32_SFLOAT`, and four things must agree:
  `glm::perspective` with near and far swapped, clear to `0.0`
  (`kClearDepth`, `render/formats.hpp`), compare `GREATER_OR_EQUAL`, the float
  format. Break one and geometry vanishes or z-fights; a normal projection
  with `GREATER` draws far surfaces, which back-face culling can disguise.
  Shadow maps are reversed too, so their bias is negative.
- The Y flip is a negative-height viewport (`flipped_viewport()`);
  projections stay conventional. Geometry winds counter-clockwise with +Y
  up, culled with `frontFace = COUNTER_CLOCKWISE`, which holds because of
  the flip; settled by experiment.
- `SV_VulkanInstanceID` and `SV_VulkanVertexID`, **never** `SV_InstanceID`
  or `SV_VertexID`: Slang lowers those to index minus base, so every draw
  reads object 0 or the first mesh's vertices.
- slangc runs with `-matrix-layout-column-major`, or every GLM matrix is
  silently transposed.
- `view_at` in `shaders/lib/cluster.slang` removes TAA's jitter, and
  `distance_from_depth` there is the one depth -> distance conversion.
  Cluster addressing lives only there too. Reconstruct view positions
  through them, never inline.
- Shader colour output is linear; the swapchain is `_SRGB` and encodes.
  Author in sRGB and call `srgb_to_linear`.
- Bindless binding 2 is read-only buffers, 4 writable and compute only;
  a sampled slot is always `READ_ONLY_OPTIMAL`, a storage slot `GENERAL`,
  and barriers must land there. `vulkan/bindless.hpp` and
  `shaders/lib/bindless.slang` must agree; only validation checks.
- All device memory goes through VMA, and every `vkCreate*` and its
  `vkDestroy*` pass `memory::vulkan_callbacks()`.
- Terrain samples are bit-exact across chunks because every chunk runs
  the same operations in the same order: no reordering octaves, no
  per-chunk vectorisation differences, `-ffp-contract=off` on the terrain
  sources and on everything including Jolt. Voxel sizes and the macro
  lattice spacing are powers of two.
- Jolt is deterministic only given the same calls in the same order, body
  creation and removal included: add bodies in registry or grid order,
  never in the order the worker pool finishes.
- `main` ends through `ModHost::exit`, never by returning once .NET has
  started: .NET's own shutdown runs only if it ends the process
  (`docs/mods.md`). What must be destroyed goes in a scope before it.
- `src/mods/wire.generated.hpp` and `managed/Encke.Api/Wire.generated.cs` are
  written from `managed/wire.json` by the build. Editing them is lost work.
- Nothing whose order can reach a capture comes from a C# `HashSet`, or from
  anything ordered by `string.GetHashCode`: .NET seeds it anew every run.
- Dynamic rendering and synchronization2 only: no `VkRenderPass`, no
  `VkFramebuffer`, and device selection requires every feature used, so
  nothing needs a fallback.

## Played tests: how the game's behaviour is verified

`tests/game` plays the game itself, the Vera Rubin's models, the physics and the mods
together, without a window or a GPU: `PlayedGame` (`tests/game/played_game.hpp`) turns
knobs, holds actions, looks at a switch and touches it, saves and loads, waits with
`until`, and reads what a display says and where the orbit goes.

- **What can be said in numbers or words goes in a test there**: what a ship does, what a
  page says, whether a switch is where the pilot looks. A scenario is for what it looks
  like, and needs no more steps than get it there.
- What a system does by itself is in `managed/Tests`, against her real files.
- Prefer `until` with a limit to a counted wait, and a check against physics (energy,
  Kepler) to a number copied from a run.
- Everything is loaded before the first step, so a test plays the same to the last bit
  each time. They run beside one another under `ctest -j 4`: they mesh no terrain.

## Scenarios: how changes are verified

`encke --scenario file.json` runs settings, then steps in order, then quits,
exit code 1 if a step failed. Files live in `scenarios/`; captures go to
`scenarios/out/<name>/`, and `scenarios/compare.ps1` compares them with
`scenarios/reference/<name>/` byte for byte, then pixel by pixel with a diff
image. A few pixels off by one, the rounding a rebuild can leave in a thin line
through TAA, pass as `close`. `-Accept` promotes out to reference; `-A x.png
-B y.png` compares two files, exactly.

`--scenario` can be given more than once: the files run in turn in one
process, so startup and the first settle are paid once. Between files
`App::reset_for_next_scenario` restores the settings, the camera and the
ships' poses from before the first, destroys spawned bodies and rebuilds
physics from nothing; the octree and the assets stay. A file's captures
come out the same merged as alone. `scenarios\run.ps1 [names]` runs every
non-interactive scenario that way, then compare.ps1; `-Separate` runs one
process per file. Files whose `scene`, `mods`, `srgb_ui` or `collision_lod` differ
cannot share a process (`run.ps1` splits by scene and mods itself), and an
`interactive` one must come last. `"mods": "game"` loads the guides' examples beside the
game, to capture one (`poster.json`). A file's `game` setting names another of the
game mod's scenes to put in the field or in space, and may differ between files.

- **Verify visible changes with a scenario, not by eye.** Run the covering
  scenarios before a change (accepting captures if there is no reference)
  and after it. An unexpected diff is a regression until explained; an
  expected one is shown to the user with its diff image before acceptance.
- **Write a scenario for every new feature that can be seen and every bug found
  by eye**, from F3 poses (F3 copies the camera as a `camera` step), and a played
  test for what it does.
- **Add ops and settings freely** in `src/scenario` and `App::run_step`,
  with a case in `tests/scenario/scenario_test.cpp`. Never work around a
  missing op with an env var, flag or temporary code.
- `settle` is what makes captures reproducible: at least `min_frames`, then
  the octree showing its leaves, every asset landed, streaming idle, every
  body asleep. `capture` does not settle; it discards TAA's history and
  captures one jitter cycle later. Put a `settle` before it.
- A scenario pins animation at t = 0, hides the overlay, and ignores the
  keyboard and mouse (the machine is shared), the UI included. It neither
  reads nor writes `imgui.ini`, so windows open where they first open, and
  it runs the repo's bindings without the user's `input.json`. A capture showing
  the overlay wants `"stats": false`: the frame stats are timings. Physics
  steps once a frame under a scenario. Steps run within a frame until one waits, before
  anything that frame updates.
- With `"frame_limit": false`, in space, the frames of a `wait` or an `action` are not
  drawn (`App::passes_unseen`): all else goes on, and `settle` and `capture` draw every
  frame that a picture depends on. To watch one, turn the limit on.
- `fly` runs with the octree live, so its runs differ; `walk` counts physics
  steps. `spawn` drops a grid of boxes or spheres. `model` places a glTF from
  `assets/` to look at, and `light` a spot lamp. `page` has one of the ship's
  displays show a page, at any seat. `knob` turns one of its knobs: the Vera Rubin
  starts cold and dark, so a capture of her displays or dome, or a flight, starts her
  power first: `power_start.json` by touch, the start of `flight.json` by `knob`.
  `save` saves the game beside the captures and `load` goes on from that in a new game, in
  space only; no scenario saves by itself.
  `look` turns the pilot's head, and the action `press` touches what the frame before
  had in the middle of the view. With the setting `"helm": true` the pilot flies on while the
  camera is out of the seat, to see her burn from outside. `action` holds an action
  at a value for some frames, in place of the devices, and with `"hold"`
  through the steps after it; it counts frames, so walking by it is not
  reproducible where `walk` is.
- Positions are in the test scene's frame: metres from the middle of the
  floor, +Y its up. In the space scene the camera rides the ship and its
  poses are in the ship's frame, +Y the bow. A scenario holds her orbit, so the
  Earth stands still under her while speeds read as in orbit; `"orbits": true`
  lets it go, and no `settle` passes after that, nor while she burns or turns.
- Two runs of a scenario are byte-identical; keep it that way. The one
  known exception is `debug_views/cluster_heat.png`, which shows the frame
  stats, which are timings. A capture that changes with the machine's load
  means something still moving when `settle` passes: settle's frame count
  depends on the terrain and asset workers, so anything it lets through
  still in motion lands wherever that count leaves it. A 5 ms sleep a frame
  is a quick way to test for it.
- **One Encke at a time**, and no build or test run beside it: each field run
  takes every thread for terrain, so two are slower than one after the other
  and run the machine hot.
- **Do not run a scenario ending in `interactive` unattended**: it never
  quits (`boxes.json` is one).
- Clustered against brute force (`debug_views.json`) is the check for any
  lighting or clustering change.
- Baked surface maps are kept in `cache/` at the root, gitignored, shared by
  every preset, and scenarios read them. **Keep the cache from run to run**:
  it is what spares each cold start the bake, and a file invalidates itself
  when the terrain spec's hash or its canary rows differ
  (`docs/terrain.md`), which covers a change of seed, graphs, layout, ground
  textures or noise arithmetic. Do not clear it as routine, before a
  scenario run or to chase an unrelated diff. The one case that warrants
  `scenarios\run.ps1 -ClearCache` (`encke --clear-cache`) is a change to
  `ground_materials` or to the bake's own code (`terrain/surface_map`) whose
  captures show no diff: the canaries are a sample of rows and can miss it.
  Clear once then, and keep the cache again after.
- Under clang-sanitize the binary needs `F:\msys2\clang64\bin` on PATH for
  the ASan runtime, or it exits with `0xC0000135`.

## Toolchain and build

Windows host, **MSYS2 toolchains**, not MSVC: GCC 16.2.0 at
`F:/msys2/ucrt64/bin`, Clang 23.1.4 at `F:/msys2/clang64/bin`, Ninja, vcpkg
triplet `x64-mingw-static`, `VCPKG_ROOT` in the environment
(`F:/Programming/vcpkg`). The MSVC branches in `CMakeLists.txt` are
untested.

**Use `.claude\cmake.ps1`, not raw `cmake`**: it puts the preset's toolchain
on PATH (see the PATH trap).

```powershell
.claude\cmake.ps1                                  # clang-sanitize, incremental
.claude\cmake.ps1 -Run                             # build, then execute
.claude\cmake.ps1 -Test                            # build, then ctest
.claude\cmake.ps1 -Preset release -Run             # perf check
.claude\cmake.ps1 -Target encke                    # a specific target
build\clang-sanitize\encke_tests.exe "[camera]"    # one test tag
```

- **Build `clang-sanitize` and nothing else**, unless the user asks or a
  reason below applies: `release` for measuring performance (`-O3`, no
  `_GLIBCXX_ASSERTIONS`, which block vectorisation), `gcc-debug` before a
  commit that touched build flags or headers. A three-preset sweep is
  minutes for nothing; a `CMakeLists.txt` change is not a reason.
- **Do not pass `-Configure`** unless something is stale: it re-runs
  `vcpkg install`, minutes even warm. CMake re-runs itself when
  `CMakeLists.txt` changes. Changing a preset's cache variables, or editing
  an overlay port (bump its `port-version`), does need it. Prefer
  incremental builds over `-Clean`.
- `clang-sanitize` is built at `-O2`, `gcc-debug` at `-Og` for the debugger
  (`ENCKE_DEBUG_OPTIMIZATION`). Outside the terrain and Jolt sources the
  compiler may fuse multiply-adds, and which ones depends on the optimisation
  level, so captures compare only within one preset. The references are
  clang-sanitize's; changing its flags or compiler can call for new ones.
- `.claude/` is gitignored; the script hardcodes MSYS2 paths.
- `clang-sanitize` lives in the gitignored `CMakeUserPresets.json`;
  `clang-sanitize-base` in `CMakePresets.json` supplies the flags. Presets
  set `CMAKE_CXX_FLAGS` wholesale, so a flag added to one reaches no other.
- Tests are Catch2 in `tests/`, one `<name>_test.cpp` per unit, each listed
  in `encke_tests`. Every source but `main.cpp` builds into `encke_core`, an
  OBJECT library, so the replacement `operator new` in `core/memory.cpp` is
  always linked. `catch_discover_tests` runs in `PRE_TEST` mode.
- The .NET 10 SDK builds `managed/` and `mods/` as part of the same build,
  into the preset's directory. Its xUnit tests are one ctest, `managed`; what
  needs the real runtime is Catch2, `[mods]`.
- `compile_commands.json` is exported per preset, for clangd.

### Making a package

When the user asks for a new package, a build for their friends:

1. Read `package/README.txt` against what changed since the last one: the
   cold start's steps and labels, the keys, the requirements. It speaks as the
   user, so write changes with the humanizer skill and show them.
2. `package\package.ps1` builds the `package` preset and writes
   `build/dist/encke-dev-<yyyymmdd>-win64.zip`. The preset's first configure
   takes minutes. A second package on the same day replaces the first.
3. Try the zip, not the build directory: unpack it outside the repository, in
   a folder with an accent in its name, with a bare PATH. Run `flight.json` and
   `walk.json` from it, and start it plainly once. It must load .NET from its
   own `dotnet/`. It writes to the user's real `%APPDATA%\encke`: remove what
   the test added there, never `input.json`.
4. Show the user the zip and **ask before uploading**: the repository is public.
5. Commit and push first, so that the tag has the source of the zip. Then a
   GitHub pre-release, dated and without a version number:
   `gh release create encke-dev-<yyyymmdd> <zip> --prerelease --target <commit>`,
   with notes on what is new and how to start. The `.debug` file is not
   uploaded; keep it for reading that build's crashes.

### The PATH trap

A bare `cmake --build` from a terminal fails with no diagnostic, only
`FAILED: ... main.cpp.obj`. `c++.exe` runs fine on a bare PATH, but
`cc1plus.exe` in `lib\gcc\x86_64-w64-mingw32\16.2.0\` cannot find
`libgmp-10.dll`, `libisl-23.dll`, `libmpc-3.dll`, `libmpfr-6.dll` and dies with
`0xC0000135`. Prepending `F:\msys2\ucrt64\bin` fixes it. The loader error
names `api-ms-win-crt-*.dll`, which is a red herring. CLion is unaffected, as
is clang, which compiles in-process.

## Code rules

- **C++23**, no extensions, hidden visibility, PIC; AVX2/FMA is a baseline
  (`-mavx2 -mfma`), so no pre-Haswell CPUs.
- Warnings: `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion
  -Wshadow -Wold-style-cast`. Spell out narrowing and signed/unsigned casts;
  no C-style casts. Not errors, but the build stays clean. Clang warns on
  designated initialisers that skip a field: name them all.
- `std::array` needs double braces for GCC.
- GLM, measured against 1.0.3 under this project's flags:
  - `GLM_FORCE_DEPTH_ZERO_TO_ONE` is set; without it depth is OpenGL's -1..1.
    Matrices are column-major, right-handed. The Y axis is fixed by the
    viewport, not a flag.
  - `GLM_FORCE_EXPLICIT_CTOR`: no implicit conversions between vector types.
    `GLM_FORCE_SIZE_T_LENGTH`: `.length()` is `size_t`.
  - **No GLM type is `constexpr`**: `GLM_FORCE_AVX2` forces
    `GLM_HAS_CONSTEXPR` to 0. A `constexpr f32vec3` is a compile error; use
    `const`.
  - Default types are packed (`vec3` is 12 bytes, align 4), so vertex
    structs upload as written. `aligned_vec3`/`aligned_vec4` opt into SIMD
    per type, and only they reach GLM's SIMD paths; geometric functions are
    SIMD only for 4 components. **Never add
    `GLM_FORCE_DEFAULT_ALIGNED_GENTYPES`**: it silently pads vertex structs.
  - A quaternion constructs `(w, x, y, z)` but stores `x, y, z, w`.
  - `GLM_ENABLE_EXPERIMENTAL` is on for `gtx/`, which has no stability
    promise between releases.
- **Keep incremental builds cheap.** One subject a file; split one that has
  grown a second. Glaze goes only in `*_json.cpp`: it is the slowest thing to
  compile here. A header others name an enum or a small struct from holds
  only that (`render/view_options.hpp`), and includes no more than it needs.
- A number to tune goes in `assets/config/*.json`, with its comment, and in
  the struct in `config/`; every key is required and unknown ones are errors.
  One an array or buffer is sized by goes in `config/*_sizes.hpp`.
- A glaze-reflected type must not be in an anonymous namespace.
- The one asset worker and the terrain worker pool are the only threads
  besides the main thread, Jolt's and .NET's own; only the main thread touches
  the registry and the `AssetManager`, and only it calls C#.
- **C# is written for people to read**, since they will learn modding from it.
  Everything public in `Encke.Api` has a doc comment, or the build fails; it
  gives units, frame of reference, thread and what happens on failure. A new
  part of the API brings a page in `docs/modding/` with an example the tests
  build. The game mod's code is commented as the example others copy.
