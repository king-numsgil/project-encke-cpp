# Physics and movement

`physics::PhysicsWorld` runs Jolt, built double precision and deterministic
(see `docs/dependencies.md`): a fixed `step_hz` (60) steps a second,
positions in f64 world space end to end. An entity with a
`RigidBody` is a root, or a ship's child while aboard, whose `Transform` the
world writes after every step, interpolated between the last two steps by
how far the wall clock is between them. `update` runs after the pool's drain
and before `Scene::update`.

Every tuning number is in `assets/config/physics.json`, read once at startup;
names like `max_steps` below are its keys. Capacities are in
`config/physics_sizes.hpp`.

| Source in `physics/` | Has |
| --- | --- |
| `physics_world.cpp` | starting Jolt, adding bodies, `update`, the step |
| `ship_spaces.cpp` | ships' spaces, hulls and flight, and what crosses into them |
| `cube.cpp` | the cube around the player's ship in space, and what is outside it |
| `rail` | how something falls when nothing touches it |
| `character.cpp` | the walking character |
| `collision_ground` | `CollisionGround`: terrain chunks as static bodies |
| `collider_shapes` | Jolt shapes for props, model parts and hull pieces |
| `space` | `Space`, one Jolt system and its frame, and a ship's volume |
| `gravity` | which body pulls, and which way is up |
| `collision_view.cpp` | the debug view's triangles |

`jolt.hpp` is what they share of Jolt, `world_impl.hpp` what `PhysicsWorld`
holds. No header outside `physics/` includes Jolt. A new source that does
goes in `CMakeLists.txt`'s `-ffp-contract=off` list, or clang fuses Jolt's
inline maths there.

## Stepping

- Live, wall-clock time goes into an accumulator and Jolt always takes fixed
  1/60 s steps, at most `max_steps` a frame; a variable step would
  break determinism and the solver's stability. Under a scenario it is one
  step a frame, whatever the frame took, so frame N is the same simulated
  instant on every run.
- Gravity is each body's own. The system's gravity is zero; before every
  step each awake body gets a force toward the centre of the `Body` whose
  surface is nearest, `Body::surface_gravity` at the radius and inverse
  square beyond. In space it is the one whose sphere of influence it is in (In
  space, below). Nothing assumes a world up.
- Bodies are swept (`EMotionQuality::LinearCast`). Tested only where each
  step ends, a half-metre box dropped from 60 m passed a one-sided terrain
  triangle between two steps.
- Threads: Jolt's own `JobSystemThreadPool`, `logical - physical` threads,
  named `physicsN`, plus the main thread, which runs jobs while it waits.
  They are the hyperthreads beside the terrain workers; Jolt's step is
  pointer chasing and branches, which shares a core with the terrain's SIMD
  better than more SIMD would. With no SMT the main thread steps alone.
- Jolt allocates through mimalloc when it is on. The hooks are set before
  anything of Jolt's exists, broad-phase tables included, which is why
  `init` builds its `Impl` after setting them.

## Determinism

Jolt is deterministic only given the same calls in the same order, body
creation and removal included. Collision chunks come back from the pool in
whatever order they finish, so a built chunk becomes a body only once every
chunk asked for is back, and then all in grid order (`CollisionGround::add_built`);
eviction is in grid order too. Between two bodies with terrain the order is
the one they were first asked for ground in, which bodies do in registry
order; never their terrains' addresses, which differ from run to run.
Everything else is created in registry order.
Static colliders and ship shapes are taken in by their `order`, which comes
from where a part is in its ship's files, and by entity where those are alike
(`in_entity_order`), never in the storage's newest-first. Entity order alone is
not enough: a model's parts arrive in batches as files load, and terrain chunks
take entities in whatever order the workers finish, so the same parts have other
numbers on another run. The order of a hull's pieces reaches the rounding of
its centre of mass and which contacts are solved first. A part's pose in its ship's frame is composed down
the parent chain from the ship (`pose_in_ship`), not taken out of the two
WorldTransforms, which rounds differently depending on where the ship stood
when the part arrived. Both were ways a run's physics depended on asset
timing; with them gone, a scenario after `PhysicsWorld::rebuild` captures
the same as one in a fresh process.
`boxes.json` twice is byte-identical with Jolt on four threads; the first
run without `add_built` differed. `physics_world_test` drops a box twice and
compares to the bit.

## The ground

The terrain at `collision_lod` (1: 0.5 m voxels, 16 m chunks):
collision chunks meshed on the worker pool by the same sampler and Surface
Nets as the drawn chunks, without morph targets or skirts, as static
`MeshShape` bodies. They are built around each held or awake body, its bound
plus `collision_margin`, independent of the camera, as a server's would be.
LOD 2 visibly buried crates' edges in the drawn ground; LOD 1 and 0 did not.
The `collision_lod` scenario setting overrides it.

- A new body is held out of the simulation until the chunks around it are
  built, and while any chunk a moving body needs is still building, no space
  steps at all. So nothing falls through ground on its way, and the
  simulation does not depend on how long the pool took.
- Every body, asleep or not, keeps the chunks within its bound plus twice the
  margin; a chunk nobody has kept for `collision_keep_steps` (five seconds) is
  removed.

## Static colliders

- `Scene::add` tags every cube and sphere it places with a `StaticCollider`
  (`physics/components`, Jolt-free). The Moon and the spinner are untagged;
  the helmet has none. Static props carry `kStaticProp` as user data, which
  tells them from ground chunks in the collision view.
- A glTF model collides if its `ModelSpawn` asks: `Collision::Mesh` gives
  each part a static `MeshShape` of its own triangles, kept on the CPU
  (`ModelPart::collision`) after the vertices go to the GPU;
  `Collision::Hulls` gives each part the convex hull of its vertices (the
  torchship's seats). As meshes, nodes with a `joint` extra
  (`ModelNode::moving`: doors, hatches, view domes, the ladder) are left out
  with their subtrees, and so are nodes named by `no_collision`.
- Colliders sit on child entities, so `add_static_colliders` reads
  `WorldTransform`. It runs after startup's `propagate_transforms` and again
  after every `Scene::update` that leaves no model still to spawn, making
  bodies for each `StaticCollider` without a `StaticBody` yet. Shapes are
  cached by mesh and scale.
- All of a scene's models are taken in at once, in the order of
  `StaticCollider::order`, which comes from where a part is in its ship's
  files. Taken as each file loaded, the batches and the entities' order
  depended on what was loaded already, and a character came to rest a hair
  apart in a scenario run alone and after another. Until the last model has
  loaded, nothing aboard is solid.

## Ships: a physics space aboard

An entity with a `ShipSpace` gets a second Jolt `PhysicsSystem`, fixed to its
frame, for what is aboard. The world's space is the first of
`Impl::spaces`; all step one after another each step, sharing the job system
and temp allocator. Aboard, positions are small numbers whatever the ship
does.

- A ship's gravity is one vector in its frame: the world's at the ship less
  the ship's acceleration, set on its system before each step. Landed, it is
  the planet's; under thrust or in free fall it follows with no other code.
- Its shapes come from its model. Nodes with a `physics` extra become
  `ShipShape`s (`ModelSpawn::shapes_ship` names the ship). `VOL_` nodes are
  its volume, each a convex piece kept as planes in the ship's frame. The
  rest are its hull, each a convex hull or box, which `take_shapes` makes
  into one `StaticCompoundShape` and a dynamic body on the ship's root of
  `ShipSpace::mass` (270 t for the torchship, 700 t for the Vera Rubin, wet), inertia scaled to it. It
  sets off with `ShipSpace`'s velocity and spin.
- With a body, the ship's frame follows it step by step (`follow_ships`):
  pose, velocity, spin, and acceleration from the change in velocity. A ship
  without hull pieces holds still where its Transform is, and its frame is
  read from that across updates (`Impl::sync`), as the unit test's is. Its
  pose is sampled only in an update that follows steps, so the velocity is
  the way it came over the time those steps covered; nothing moves a ship by
  its Transform yet, and no test does. The interior is parented to the
  ship's root, so it goes where the body goes.
- A `VOL_` piece with no mesh, or one whose triangles have no area, has no
  planes and is left out with a warning: every point is inside no planes.
- If the world has no room for the ship's body, it has none and stays where
  its Transform puts it, logged once.
- Crossing is by sphere against the volume (`Impl::transfer`, before every
  step). A body, by its bound, or the character, by its capsule's middle and
  radius, enters a ship as soon as it reaches into the volume, and leaves once
  clear of it by `ship_space_hysteresis`. It is made again in the other space
  with its world pose and velocity, its frame's velocity and spin taken off
  or added, and its Transform reparented to the ship or back to the world.
  The ship itself never crosses; terrain is built only for the world's space.
- The torchship's door volumes stand out past its closed leaves, so a body
  pressed against a closed door from outside reaches the door's volume before
  the solid hull stops it. A capsule held off the door by its radius stops
  short of the volume with its centre, which is why crossing is by sphere.
  The door volumes are the portals.
- A `StaticCollider` names the space it is fixed in and whether the world
  has it too. A ship's models are in the ship's alone, `indoors` or not, which is
  about light: the Vera Rubin's hot bay is lit from outside and walked in. Her
  render hull collides nowhere, the `COL_` compound standing in for it.
- `physics_world_test` hangs a turned ship over the pole with a floor only in
  its space, drops one box inside the volume and one beside it, and walks a
  character off the floor and out. `scenarios/torchship.json` drops crates on
  D2 and walks out the cargo door, byte-identical across runs.
  `scenarios/vera_rubin_walk.json` walks each of her decks, the hot bay's
  platforms, and out.

## In space: rails and the cube

Orbits are not Jolt's job. Its double precision is for positions: velocities are f32,
which near the Earth, at 7.7 km/s, come in steps of 0.5 mm/s, where one of the Vera Rubin's
RCS stations gives her 3 mm/s a step. So the engine keeps the orbit, in f64, and Jolt has
only what differs from it.

- **Stars, planets and moons are `Primary`s** (`world/orbits`), a tree with the Sun at the
  top. Each goes round its parent on a Kepler ellipse that nothing disturbs, so where it is
  follows from the clock alone (`motion_at`): no error grows, and nothing of it is saved. What
  the game adds is in `mods/base/scenes/space.json`.
- **One body pulls at a time**, the one whose sphere of influence a thing is in, as in KSP. A
  sphere reaches `a (m/M)^(2/5)`, worked out in C# (`CelestialBody.Reach`): 66,200 km for the
  Moon, 925,000 km for the Earth. The top of the tree has no edge.
- **Places are from the centre of the body a thing is about**: `RigidBody::around`,
  `Rail::around` and `Space::around` say which, and its `Transform` is that body's child. So no
  number has the Sun's distance in it, which would leave steps of 30 micrometres.
  `between` gives one body's motion from another by way of their lowest common parent.
  Null is the world's own frame with the pull of the nearest surface, as the field has it.
- **Crossing into another sphere** (`cross_spheres`, after each step) changes what the cube is
  about: its position and velocity are converted, and those of all that is in it with them
  (`carry`). Jolt hears nothing of it, and nobody aboard feels anything. The pose of the step
  before is converted with the clock of that step, or a frame between the two would jump. What
  is outside the cube crosses by itself. There is no hysteresis: the motion is kept to
  rounding, so a ship that has crossed is on her way in.
- The **clock** (`PhysicsWorld::clock`) is the seconds the orbits have run. It stands while a
  scenario holds them. It begins at 0 in every game, and C# adds what a save had
  (`SimWorld.ClockBefore`) and starts the bodies from there.
- A **rail** (`Rail`) is a position and a velocity about a body. `advance` steps it by
  velocity Verlet at the physics' rate. It is not kept as an ellipse, since thrust
  changes it at every step and since a ship may pass through a planet, inside which
  `gravity_at` holds the pull at the surface's.
- The space scene's player ship has a `CubeOwner`. Once she has her body, the world's
  `Space` is a **cube** around her centre of mass, `cube.size` in `physics.json` along a side. Its
  frame does not turn, and its position and velocity are her rail's. The field has no owner:
  its frame is the identity, as ground needs.
- After Jolt's step, `advance_cube` takes the rail on, then adds to it what the step did to
  the owner, thrust and collisions alike, and takes the same off everything in Jolt. So she
  is at rest in the middle again, and `flight.max_speed` does not bind her.
- The owner gets no gravity in Jolt. Everything else in the cube gets the gravity where it is
  less the gravity where she is. 5 km over her that comes to some 20 m in a minute.
- Aboard a ship, what is felt is her change in velocity less what gravity gave her in that
  same step (`Space::fallen`). Gravity where she is now would be another step's, and
  loose things would drift.
- Outside the cube nothing is in Jolt. `follow_rails` takes a body out once its centre is
  `cube.hysteresis` past a face, and then advances its rail and turns it by its spin. Within the
  face it is put back, by entity order. A flown ship is still flown out there.
- In the cube there is no drag and no sleep. What stands dead still does not keep the world
  from being idle (`still_loose`).
- A scenario **holds the orbits** (`hold_orbits`) unless its `orbits` setting lets them go:
  a settle takes another number of frames on every run, and at 128 m a frame no capture
  would match. Held, nothing falls and no rail moves on. Velocities stay what they are and thrust
  changes them, so displays read as in orbit, and in the cube things still move about one
  another. The world is idle once all in the cube is at rest in it; with the orbits
  going it never is.
- `RigidBody::position` is from the body it is about for whatever is not aboard, in the cube as
  well, and `Impl::motion` has how a body moves there, in Jolt or not.

`tests/physics/cube_test.cpp` sends a rail and a ship once round against Kepler's period,
with a crate loose aboard, passes one ship through another's cube, and takes a ship and what is
around her into the Moon's sphere and out of it. `tests/game/moon_flight_test.cpp` does that with
the whole game. `scenarios/orbit.json` lets the Vera Rubin go round for half a minute.

## Flying a ship

A `ShipFlight` beside a ship's `ShipSpace` makes it flown: the space scene's
Vera Rubin has one, the field's torchship does not. What its engines do is the game's to
say, in C#: before every step `Impl::fly_ships` hands each flown ship's velocity,
rotation and spin to the function given to `PhysicsWorld::set_flight`, and applies the
acceleration and spin that come back. Without one, ships coast. `docs/mods.md`
has the way there and back. What the displays read, `ShipFlight`, gets its velocity at
the step's end (`note_velocities`), so that it goes with the position beside it.

In `mods/base/Flight`, `PilotInput` turns actions into commands, `Helm` says who
may use the controls, which other mods may then change (`docs/mods.md`), and
`FlightController` is the controller, a pure function with its own test. Limits are those of the module with `flight`
(`mods/base/modules/vera_rubin_rcs.json`), over the mass of the whole ship, but for
`flight.max_speed` in `physics.json`, which is Jolt's.

- The pilot's directions are those of the view domes, lying back for a burn:
  ahead is the ship's +Y, up its -Z, right its -X. `default.json`'s
  `attitude` and `strafe` are as a stick reports them, back and down
  positive; `PilotInput` turns them to nose up and up.
- Under flight assist the stick asks for a turn rate and the RCS works toward
  it, each axis on its own; centred, it stops the turn. Off, the stick is
  torque. Drift is never cancelled in either.
- The torch pushes ahead only, and is simulated (`docs/ship-systems.md`): it gives
  1 g with the lever full and its neon on AUTO, half as much again while `boost` is
  held, and up to some 6 g by hand. `FlyingShip` hands the
  controller what the torch and the candles give over a step and what the ship weighs, a
  `MainDrive`. Lit candles push at idle whatever the lever does, astern or
  without avionics too. A
  ship without a torch has `drive_g` and `boost_g` in that module, and asks
  for nothing. Without avionics nothing answers the controls. Below the lever's
  centre the RCS pushes astern, at a fraction of that. The RCS is sized for
  a 15 s flip, a 130 kN station at each end; roll is given the same angular
  acceleration as pitch and yaw, a guess.
- The mass that falls is the game's alone. Jolt's body keeps the one the ship was
  made with, which only a collision would show, since what comes back from the
  game is an acceleration. Turning takes as long however light she gets.
- Thrust is a force through the centre of mass. Spin is set outright, since
  the controller has kept it to what the RCS can do; so Jolt's inertia for the
  hull does not enter.
- **Jolt's defaults stop a spaceship.** A body is clamped at 500 m/s, loses
  5% of its velocity and spin a second to damping, and is put to sleep, its
  velocity zeroed, under 3 cm/s. A flown ship's body turns all three off
  (`make_ship_body`). It never sleeps, so `idle()` leaves out one that stands
  dead still in the cube and is asked nothing (`still_ships`).
- A new game begins on a circular orbit 400 km up (`course` in `scenes/space.json`):
  7.67 km/s, once round in 92 minutes. A ship that comes down goes
  through the ground. Aboard it is weightless but for the ship's own acceleration.

## The walking character

A capsule standing on its feet, Jolt's `CharacterVirtual` in `PhysicsWorld`
(`add_character`), in whichever space it stands; `render/walk_camera` puts
the camera at `eye_height` above its feet. Its numbers are `character` in
`physics.json`.

- Kinematic, stepped once per physics step before Jolt's. `step_character`
  follows Jolt's CharacterVirtual sample with the up generalised: on walkable
  ground it takes the ground's velocity plus its own, easing toward what is
  asked at `ground_response`, and jumps at `jump_speed`; in the air it keeps
  its fall and eases across at `air_response`. `ExtendedUpdate` climbs
  `step_up` and keeps to the ground `step_down` going down.
- No gravity while standing on walkable ground. With it, a stopped character
  slid down any slope; with only its part along the normal it still crept a
  centimetre in two seconds. Without it, it holds to a tenth of a millimetre.
- Its up is gravity's, per step, set as Jolt's up and the capsule's rotation.
  The walk camera carries its heading onto each new up by the least turn, so
  it stays level walking round a planet. It turns only when the up or the
  mouse changes: levelled and normalized every frame regardless, the
  heading rounded once a frame, and a capture's view turned with how many
  frames its settle took.
- Its ground is built like a body's, and it is held until that is built.
- Bodies bump into it through a kinematic inner capsule (`mInnerBodyShape`),
  and it pushes them by its `mass`. The inner body is left out of
  the gravity loop (Jolt asserts on a kinematic body's inverse mass) and of
  the awake count; `idle()` asks instead that the character stand still on
  the ground, asked nothing.
- Standing and asked nothing, it stops dead below `stop_speed`. The easing
  alone never reaches zero, and `idle()` once took anything under 1 mm/s
  as still: the character crept on by micrometres a step, and a capture's
  eye moved with how many frames the octree and streaming took to settle,
  so `torchship/deck.png` changed with the machine's load.
- A `camera` step, walking, teleports the character under the new eye. The
  `walk` step counts physics steps, not frames: a frame waiting on ground
  takes no step, and counting frames made a long walk end elsewhere when the
  pool ran slower.
- `physics_world_test` drops it 2 m onto the pole, walks it, stops it on a
  slope, jumps it to v²/2g within 15 cm, and walks it into a static wall.

## The collision view

Shapes come from Jolt's own triangulation, relative to each body's centre of
mass in f32 and placed in f64, and a ship's space is carried into the world.
Only leaf shapes triangulate, so a compound is taken apart first
(`CollectTransformedShapes`); the character's offset inner capsule, a
`RotatedTranslatedShape`, hit a trap the first time the view was on while
walking.

## Camera control

X toggles between the jetpack and what the scene starts in outside scenarios:
the pilot's seat in space, on foot in the field. A scenario starts on the
jetpack; `"movement"` is `"walk"` in the field and `"seat"` in space, and
the other is refused.

In the seat (`render/seat_camera`) the camera is a child of the ship at
`Scene::pilot_eye`, the dome's design eye. The mouse turns the head and its
right button, held, zooms in to read the displays (`docs/instruments.md`):
the `seat` context, the pilot's own body, on while the mouse is held. The
`ship` context, the ship's controls, stays on when the mouse is let go or focus is lost, so the
throttle holds; out of the seat the controls are centred. In space the jetpack
is a child of the ship too, so it flies relative to it, and scenario camera
poses and F3's are in the ship's frame.

The mouse is held in both movements (`App::capture_mouse`): relative mouse
mode, and the UI gets `ImGuiConfigFlags_NoMouse | NoKeyboard`. Alt lets go of
it until Alt again (a toggle: held, it turned every key into an Alt chord and
the UI's text fields got nothing), opening F7 lets go too, and losing focus
lets go until focus returns. Space is safe only because the UI is blocked while the
mouse is held: ImGui's keyboard navigation activates the focused widget on
Space. Under a scenario it is never held.

The jetpack (`render/fly_camera`) flies the camera entity's local
`Transform`, so a camera parented to a ship flies relative to it. Mouse yaws
and pitches about the camera's own axes, Q/E roll, WASD along the view,
Space/Ctrl along the camera's up, Shift 5x, C 0.2x, and the wheel scales the
base speed by 1.25 a notch between 2 m/s and 10,000 km/s.

- The time step is wall clock from one fixed point in the loop to the same
  point next iteration, clamped to 0.1 s. Measured from where the previous
  `draw()` returned, it left out the fence wait and present, and movement
  was slow and uneven.
- The camera is flown before `Scene::update`, which composes its world
  transform; flown after, it would draw a frame late.
- The camera has no up but its own; nothing in `FlyCamera` reads world +Y or
  a planet. The environment's up is the nearest body's (`surroundings_at`),
  switching, not blending, halfway between two.
- A scenario's `camera` step takes an optional `up`, defaulting to the test
  scene's +Y, the floor's up.

## Known gaps

- The props are static: the spinner and anything moved later keep no
  collider, and a model's moving parts collide, if at all, where they were modelled,
  wherever the game has moved them (`docs/scene-and-assets.md`).
- The ship's decks are joined by ladders and the character cannot climb. The
  floor hatches are modelled open and have no colliders, so the deck centres
  are holes down the ladder shaft.
- Ship spaces: spin enters only the velocity carried across the boundary,
  not the gravity aboard (no centrifugal or Coriolis term); nothing aboard
  pushes back on the ship's body; its door and turret boxes are fixed in the
  compound, doors shut; its centre of mass is the compound's at uniform
  density, where full tanks and the drive would put it lower; a ship whose
  entity is destroyed keeps its space.
- Space: planets and moons do not turn. One ship owns the only cube, where players'
  ships in range are to share one and others to have their own. A collider
  fixed in the world is left out there. What is aboard a ship outside the cube
  still steps in Jolt. With the orbits held, a ship outside the cube that is about
  another body than it waits.
- Flying: Jolt's body keeps a constant wet mass. The pilot cannot get up and walk in space.
- Sun shadows snap their texels to a grid fixed to the middle of the scene. In space that is
  the player's ship, so on anything moving past her their edges can shimmer.
- The ship's inside is drawn from outside; the hull does not hide it from
  the culler.
- The Vera Rubin's hatches are shut to look at and open to walk on, like every
  moving part: her ladder openings are in line, so a step onto the cockpit's shut
  hatch is a fall to Engineering. Her legs and fins collide extended, stowed or not.
- Near the torchship the collision view passes `kMaxDebugLines` and drops
  shapes.
- LOD 1 collision lacks the octaves under 1 m that the drawn LOD 0 ground
  has; a resting body can sink or hover by the centimetres they add.
- Every dynamic body is swept, fast or not. Cheap for dozens; for thousands,
  sweep only the fast or the small.
- A body needing new ground halts every space while it builds, which shows
  as a hitch in a live run.
- Switching to the jetpack removes the character rather than leaving it
  standing.
- No stats-window row for the physics threads, and no step timing.
