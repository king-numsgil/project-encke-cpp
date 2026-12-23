# The next ship: a wishlist

How the ship after the torchship should be laid out, from what the prototype
taught us in the engine. The torchship (`assets/torchship/`) was made to have
something on screen, and did that job. This is what to do differently.

These are proposals, not decisions. The figures for the prototype were read from
its files. **Engine** marks a wish the engine cannot use yet, so the art would come
first and the code after.

## The short list

If only some of this happens, these are the ones that are expensive to change once
a ship is modelled:

1. Every doorway fits a standing person, with room to spare.
2. Decks are modules of one size, with one kind of connection between them.
3. Every switch, key and knob is a node of its own, with an id.
4. The hull collider has real openings where the doors are.
5. Mass, tanks, engines and thrusters have positions, from the math.
6. Everything code has to find is a named node, never a number typed into C++.

## Numbers to settle before modelling

The prototype's flight figures were picked to feel right. The new math should give
these first, since they decide the ship's shape:

| Quantity | Prototype | Why the layout depends on it |
| --- | --- | --- |
| Dry and full mass | 270 t, full, never changes | Tank volume, and so the ship's length |
| Centre of mass, full and empty | Even density over the hull | The main thrust must pass through it, or the ship turns under power |
| Main thrust | 7.9 MN, 15.9 MN boosted (3 g and 6 g) | Size of the drive, and the structure that carries it |
| RCS thrust and positions | Two stations of 32 kN, on no particular spot | Turn rates should come from where the thrusters are |
| Moments of inertia | From the collider | A 35 m by 8.5 m ship should roll faster than it pitches. The prototype turns alike on every axis |
| Waste heat | Not counted | Radiator area, which may be the largest thing on the hull |
| Propellant and its density | Not counted | Tank volume again |
| Radiation from the drive | Not counted | Shield mass, and how far the crew sit from the reactor |

## Room for people

The walking character is a capsule 1.8 m tall and 0.6 m wide, with its eyes at
1.7 m. It climbs steps of 0.4 m. It cannot crouch, crawl or climb a ladder.

| Prototype opening | Size | Fits? |
| --- | --- | --- |
| Docking doors | about 1.2 x 1.84 m | By 4 cm |
| EVA hatch | about 0.9 x 1.3 m | No |
| Crawl hatch | 0.6 x 0.6 m | No |

- Doorways at least 1.0 m wide and 2.1 m high, clear. The same for the airlock,
  with room inside for a person and both doors shut. Someone in a suit is bigger;
  settle that size first if suits will be modelled.
- 2.2 m clear under anything a person walks beneath, pipes and lamps included.
- A small opening is fine where nobody has to pass, or where crawling through it
  is the point. That one needs the engine to crouch first.
- **One way between decks that is not a ladder down the middle.** The prototype's
  open hatches leave a hole through the centre of every deck. Put the ladder to one
  side, in its own trunk, with a landing on each deck.
- Each ladder is a node at its foot, facing the climber, with its height.
  **Engine:** climbing.
- Work under thrust and in free fall. The floor is toward the drive under thrust,
  and there is no floor without it, so handholds and strapped-down stowage belong
  everywhere.
- Repairs are by hand, so whatever can break is within reach, behind a panel that
  opens, with space for a person in front of it. Whatever needs a drydock, such as
  the reactor's shielding, can be out of reach.
- Spares need a place aboard.

## Decks as modules

A ship is to be made of slots with modules in them, perhaps one per deck. The
prototype cannot be split: its deck heights vary from 2.8 to 3 m, one volume spans
D2 to D4, and the hull is a single mesh of 128,000 triangles.

- **One deck height** throughout, 3 m say. A taller module takes a whole number of
  them.
- **One outline** where modules meet: the same diameter, ladder trunk position and
  connection points on every deck. Taper only at the bow and the drive.
- **A module's origin** is the centre of its lower face, on the ship's axis. Placing
  one is then a height and nothing else.
- Each module brings its own hull section, interior, colliders, volume and textures.
  Nothing it owns crosses its top or bottom face.
- Ports for power, coolant, propellant and data at fixed spots on both faces, as
  named nodes, matching the ports ship systems will have.
- The seam between hull sections is a visible design feature, a ring or a flange, so
  that it does not have to be hidden.
- Try it early: two plain modules that swap, before anything is detailed.

## Controls worked by hand

The prototype's seat describes 108 controls a pilot could work: 108 keys, switches,
rotaries and guards over six panels. All of them are shapes in the seat's meshes, so
none can move or be clicked. Their positions are in the file, as JSON inside a string.

- **A node per control**, its origin on the real pivot, sharing a few meshes: one
  toggle, one guard, one key, one rotary, one keyswitch.
- An id that says what it does, such as `reactor.coolant_pump_a`. The JSON of ship
  systems, bindings and automation will all use it. The label on the panel is text
  for people and may change.
- Its kind, axis and positions, each position with a name and an angle.
- Controls at least 2 cm apart, or they are hard to point at from the pilot's eye.
- Panel labels legible from the seat without zooming, and checked there.
- Small readouts and warning lights are nodes with ids too.
- Lay panels out in the order of the cold start, so that the procedure moves across
  the cockpit in a way a person can learn.
- Only what the systems will have. An unconnected switch is a promise.
- **Engine:** pointing at a control, and the nodes' extras.

## Screens and seats

- Every screen has an id, a size in metres and a pixel size. The prototype has 20
  flat screens outside the seat, told apart only by numbered node names.
- A screen's node is at its centre and faces its own +Z, +Y up. The prototype's have
  their rotation baked into the vertices, so nothing says which way they face.
- A flat rectangle with 0 to 1 UVs and its own proportions; the bezel is another mesh.
- The view dome worked and stays as it is: a patch of a sphere about the pilot's eye
  with angular UVs, extents in the extras.
- **The pilot's eye, the bow sensor and each seat are nodes** in the file. All but
  the seats are numbers in C++ today.
- The large panels beside the seat are screens or are not there. Now they are painted.
- The seat reclines 64 degrees for a burn, and the dome follows. Model them clear of
  everything over that whole range. **Engine:** neither moves yet.
- Say which seat works which displays, for when a second person is aboard.
  **Engine:** all seats show the same picture today.

## Moving parts

- **One convention.** The prototype has three: some doors modelled shut with
  `open_deg`, some hatches modelled open with `close_deg`, and the seat with
  `min_deg` and `max_deg`.
- Model every part at zero, and make zero closed or stowed. Then `min`, `max`, and
  named positions such as `open`, for every joint, with turret limits included.
- The origin on the real pivot, as the prototype already does.
- No part blocks another. The cargo door's upper leaf has to open first and close
  last because of a sealing lip, which is a rule someone has to code.
- An airlock's two doors never need to be open together to pass through.
- **Engine:** moving parts are drawn, but do not move and do not collide aboard.

## Colliders and volumes

The hull collider is 101 convex slabs, each closing over whatever its band of the
hull contains. It is solid across the doorways, so an open door would still stop you.

- Convex pieces that follow the structure, walls and decks, with **the doorways left
  open**. The door's own box closes them.
- Far fewer pieces: a few tens for the whole ship.
- Simple colliders for the interior as well: boxes for floors, walls and furniture.
  The engine uses the drawn triangles now, so every pipe is something to catch a foot
  on. They need their own prefix, such as `INT_`: anything that is not `VOL_` is taken
  as a piece of the outer hull. **Engine:** that prefix.
- One `VOL_` volume a module, filling it to its faces, with no gaps between
  neighbours. Keep a door volume that sticks out past the closed leaves; that
  worked well.

## Outside

- **Radiators** as moving parts, sized by the math, kept out of each other's view
  and out of the drive's plume.
- A node for each thruster and engine nozzle: position, direction, thrust. The same
  nodes place the plumes.
- A landing or docking face that is flat and marked, with a node on the docking
  port's axis. The prototype stands on its drive.
- The bow sensor clear of the hull in every direction the dome shows.
- Hull sections, radiators and turrets are separate meshes, so what is hidden can be
  skipped and what breaks can be swapped.

## Light

There are no lamps aboard. Panels glow but light nothing, and one flat value stands
in for the rest.

- A node for each lamp: position, direction, colour, brightness in lumens, cone.
- Few and well placed. At most 64 lights can reach any one spot on screen.
- Lamps grouped by circuit, so a dark ship can be brought up deck by deck.
- An emergency set, enough to find the breakers by. The cold start begins in the dark.
- **Engine:** reading them. The plan so far was to place lamps in an editor; nodes in
  the file might replace it.

## Textures and materials

The prototype's textures take about 1.2 GiB of video memory, as the engine loads them
uncompressed. About 300 MiB of that is emission maps, nearly all black.

- **Emission only where something glows**: a small separate material for the parts
  that light up, and no emission map on the rest.
- Shared, tiling materials for walls, floors and pipes, with a few decal or trim
  sheets for labels and wear. A unique 2K set for each deck costs memory and still
  looks soft up close.
- One texel density for everything a person stands beside, higher on the panels.
- Block-compressed textures (KTX2), about a quarter of the memory. **Engine:** it
  reads PNG and JPG only.
- Opaque materials only. The engine has no glass, so no windows for now.
- Keep one-sided faces, hidden faces removed, and tangents exported.

## The files

Keep from the prototype: glTF, Y up, metres, +Y the bow, one frame shared by all
files, no node scale, and conventions written down beside the model.

- One glTF a module, one a seat, one for the shared controls.
- Names are ids. They stay the same from one export to the next, since the JSON
  refers to them: `reactor_pump_a`, not `Prop_17`.
- Extras are real JSON values. No JSON inside strings.
- No mirrored nodes: they are drawn inside out. Mirror the mesh instead.
- **The source is kept**: the script or the .blend that makes the ship, in version
  control, able to export all of it again in one go.
- **A checker** that runs on each export and fails on a missing id, a duplicate name,
  a scaled node, a joint without limits, a volume gap, a doorway too small, or a
  texture that is all one value.

## Order of work

1. The math: masses, tanks, thrust, heat.
2. A grey-box ship of plain boxes, with every node, collider and volume in place. Fly
   it, walk it, sit in it.
3. Two modules that swap.
4. The cockpit, with working controls, since the cold start needs it first.
5. Detail and textures, one module at a time.

Most mistakes in the prototype would have shown in the grey box, before any detail
was made.

## Open

- How many crew, and so how many seats, bunks and airlocks?
- Is a deck the unit that swaps, or something smaller, such as a rack?
- How large is a person in a suit?
- Does it land, or only dock?
- Does it carry turrets and torpedoes from the start? Combat comes late in the
  roadmap.
- Does it replace the torchship, or fly beside it? A second, different ship is what
  the API needs before it is called stable.
