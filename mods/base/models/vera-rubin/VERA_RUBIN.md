# G-10737 *Vera Rubin*: the engine manual

Everything the game side needs to know about this export: files, names, conventions, tanks, volumes, colliders, moving parts, screens and
materials. `README.md` is the one-page version.

Made by `VeraRubin/export_manual.py` from the exported files themselves. Don't edit it here: the next run overwrites it.

**In short:** 16 files, 63 props to place, 2,020 draws and 2.74 million triangles with everything placed, 16 volumes, 86 colliders.

## Contents

1. [Loading her](#1-loading-her)
2. [Space, units and directions](#2-space-units-and-directions)
3. [Files](#3-files)
4. [Names](#4-names)
5. [Extras](#5-extras)
6. [Props and markers](#6-props-and-markers)
7. [Tanks and volumes](#7-tanks-and-volumes)
8. [Colliders](#8-colliders)
9. [Moving parts](#9-moving-parts)
10. [Sequences and interlocks](#10-sequences-and-interlocks)
11. [Screens and controls](#11-screens-and-controls)
12. [Materials and textures](#12-materials-and-textures)
13. [Glow and temperature](#13-glow-and-temperature)
14. [What to draw when](#14-what-to-draw-when)
15. [Not in there yet](#15-not-in-there-yet)
16. [Every node, file by file](#16-every-node-file-by-file)

## 1. Loading her

1. Load the nine ship files at the same origin. They share one space and fit together as they are. **`cargo_rollers` gets no collision:**
   the rollers stand 23 mm proud of a flat floor, and walking over them jerks the camera.
2. For every node with an `asset` extra, load `<asset>.gltf` and put it at that node's world transform. **Skip this and she has no
   engines, seats, power rings or electronics.**
3. Take every node with a `physics` extra out of drawing. `VOL_*` is interior volume, everything else is outer hull.
4. Read the pose: most moving parts are exported at 0, but the legs, tail fins, their slot doors and the tail doors are exported
   **open, at their maximum**. See section 9.

## 2. Space, units and directions

- Metres and degrees. Right-handed, Y up, as in any glTF. The bow points to **+Y**.
- y = 0 is the lowest point of the tail. Standing on her legs, the ground is at **y = -2.5**. The nose ends at y = 37.8.
- The ship's axis is x = 0, z = 0. The hull is 15 m across.
- Under thrust, "down" is toward the tail, -Y, on every deck.

**Azimuth** is how our notes give directions around the axis:

| Azimuth | Direction | What is there |
| --- | --- | --- |
| 0 | +X | Cargo door, candle A |
| 90 | -Z | Main ladder, candle B |
| 180 | -X | Candle C |
| 225 | -X +Z | Hot bay ladder and its airlock |
| 270 | +Z | Spacewalk hatch, candle D. The whole cockpit faces this way |
| 45, 135, 225, 315 | diagonals | Legs, tail fins and nose flaps 1 to 4, in that order. Also the four radiator spines |

From azimuth `a` and radius `r`: `x = r cos(a)`, `z = -r sin(a)`.

**Floors.** Clear height is 2.715 m, and a deck is 8 m across inside.

| Deck | Floor at y |
| --- | --- |
| Engineering | 12.11 |
| Cargo | 15.08 |
| Quarters | 18.04 |
| Commons | 21.01 |
| Workshop | 23.97 |
| Cockpit | 26.94 |

## 3. Files

Each is a `.gltf` with a `.bin`. All of them use the images in `textures/`. Draws and triangles are for one copy.

| File | Kind | Nodes | Draws | Triangles | MB | Contents |
| --- | --- | --- | --- | --- | --- | --- |
| `vera_rubin_hull` | ship | 151 | 105 | 271,685 | 9.9 | Outer skin, legs, tail fins, nose flaps, thruster clusters, cargo door, spacewalk hatch, docking collar, guns and sensor (placeholders), all hull colliders |
| `vera_rubin_hotbay` | ship | 91 | 275 | 495,014 | 14.1 | Engine room without air: gratings, ladder, thrust frame, pipes, tail doors, bulkhead. Markers for torch and candles |
| `vera_rubin_engineering` | ship | 73 | 168 | 96,724 | 4.1 | Control station, coolant pumps, workbench, hot bay airlock. Markers for power rings 1 and 2 |
| `vera_rubin_cargo` | ship | 39 | 93 | 210,296 | 12.5 | Empty hold: racks, nets, tie-down grid, winch, loading desk, cargo airlock with its inner doors |
| `vera_rubin_quarters` | ship | 89 | 216 | 135,886 | 4.4 | Four cabins, washroom, storm stores. Marker for power ring 3 |
| `vera_rubin_commons` | ship | 61 | 131 | 108,778 | 6.1 | Galley, table, books, trainer, medical, suit lockers, spacewalk airlock |
| `vera_rubin_workshop` | ship | 72 | 173 | 119,184 | 6.4 | Benches, mill, printer, glove box, spares, repair stand, hoist. Marker for power ring 4 |
| `vera_rubin_cockpit` | ship | 95 | 91 | 96,270 | 5.1 | Console, status display, chart table, stores, oxygen, pressure hatch. Markers for the seats and electronics |
| `vera_rubin_cargo_rollers` | ship | 1 | 2 | 8,432 | 0.6 | The cargo deck's floor rollers. **Draw with `cargo`, collision off** |
| `vera_rubin_torch` | prop, x1 | 30 | 136 | 190,532 | 9.5 | The main drive, complete with lasers, mirrors, coils and bell |
| `vera_rubin_candle` | prop, x4 | 5 | 21 | 126,412 | 8.0 | One landing engine with gimbal and nozzle |
| `vera_rubin_power_ring` | prop, x4 | 9 | 65 | 57,632 | 1.9 | One ring of eight segments; segment 1 is the keystone |
| `vera_rubin_seat_pilot` | prop, x2 | 26 | 68 | 78,850 | 5.2 | Seat with stick, throttle, three screens and view dome |
| `vera_rubin_seat_rear` | prop, x2 | 18 | 50 | 49,810 | 3.3 | Same seat with one screen, no stick, throttle or dome |
| `vera_rubin_electronics_a` | prop, x25 | 1 | 1 | 328 | 0.0 | One box, system A (orange) |
| `vera_rubin_electronics_b` | prop, x25 | 1 | 1 | 328 | 0.0 | One box, system B (blue) |

**With all props placed: 2,020 draws and 2,742,697 triangles.**

A part gets its own file only if it repeats, can be swapped out, or deserves its own textures later. Everything else stays with its deck.

## 4. Names

Names are ids. They stay the same on every export unless the ship's design changes, and no two ship files use the same one.

**Pattern:** `Thing_Place_Detail_Number`, in capitals and underscores: `Locker_Suits_EVA_Door_1`, `Lights_Workshop`.
A child usually starts with its parent's name: `Airlock_HotBay` has `Airlock_HotBay_Door`.

| Part of a name | Means |
| --- | --- |
| `VOL_...` | Interior volume, never drawn |
| `COL_...` | Outer hull collider, never drawn. `COL_` plus a part's name belongs to that part |
| `Screen_...` | A display, black until the game draws on it |
| `Controls_...` | A blank control panel, for the game to draw buttons on |
| `..._Wheel` | A hand wheel, for working something by hand |
| `Lights_...` | Lamps that are always on |
| `Lamp_..._Go`, `Lamp_..._Stop` | Signal lamps for the game to switch |
| `Bank_1` to `Bank_4` | Power rings: Engineering floor, Engineering ceiling, Quarters floor, Workshop floor |
| `..._A`, `..._B` on equipment | Redundant systems: A is orange, B is blue |
| `Candle_A` to `Candle_D` | Landing engines at azimuth 0, 90, 180, 270 |
| `Leg_`, `Fin_`, `Flap_` 1 to 4 | At azimuth 45, 135, 225, 315 |
| `_L`, `_R` | Left and right for somebody facing it, or sitting in it |
| Ending in a deck's name | A part that runs through several decks, cut at the floors: `Ladder_Main_Cargo` |

**Inside a prop** the names are the same in every copy: `Seat_Couch`, `Power_Ring_Segment_1`, `Candle_Gimbal`. An id for one of them
needs the marker's name too, for example `Seat_Copilot/Seat_Couch`.

**Colours mean something:** orange is system A, blue is system B, red is emergency release or manual backup. White cases are what the crew
services by hand.

## 5. Extras

Custom properties on nodes. Numbers are numbers and arrays are arrays, never text.

| Extra | Nodes | Meaning |
| --- | --- | --- |
| `physics` | 102 | Always `"convex_hull"`: the node's mesh is the shape. Never drawn |
| `airless` | 1 | `true` on `VOL_HotBay` only: inside the ship, but no air. Ask for a suit |
| `asset` | 63 | Marker: the file to place here, without `.gltf` |
| `joint` | 206 | `"hinge"` or `"slide"` |
| `axis` | 206 | Axis of the joint in the node's own space, already in glTF axes: `"+Y"`, `"-X"` |
| `min_deg` | 167 | Hinge limit, degrees |
| `max_deg` | 167 | Hinge limit, degrees |
| `min` | 39 | Slide limit, metres |
| `max` | 39 | Slide limit, metres |
| `screen` | 56 | Name of a display or control panel. Control panels end in `_controls`, except `cockpit_hatch` |
| `seat` | 24 | Moving part of a seat |
| `eye` | 1 | Only on the view dome: where the pilot's eye is, `[x, y, z]` from the node's origin |
| `fov_deg` | 1 | Only on the view dome: how much it covers from the eye, `[across, up]`, degrees |
| `el_deg` | 1 | Only on the view dome: height of its bottom and top edges seen from the eye, degrees |
| `follows` | 1 | Only on the view dome: the part whose tilt it copies |

New for the engine: `asset`, `airless`, `seat`, `eye` and `follows`. "Nodes" counts each prop once.

## 6. Props and markers

A marker is an empty node in a ship file. Its **name** is that copy's id, its **transform** is where the prop goes, and its `asset`
says which file.

| Marker | Asset | In file | Position | Turned about +Y |
| --- | --- | --- | --- | --- |
| `Candle_A` | `vera_rubin_candle` | hotbay | 4.940, 6.580, 0.000 | 0° |
| `Candle_B` | `vera_rubin_candle` | hotbay | 0.000, 6.580, -4.940 | 90° |
| `Candle_C` | `vera_rubin_candle` | hotbay | -4.940, 6.580, 0.000 | 180° |
| `Candle_D` | `vera_rubin_candle` | hotbay | 0.000, 6.580, 4.940 | 270° |
| `Torch` | `vera_rubin_torch` | hotbay | 0.000, 9.560, 0.000 | 0° |
| `Bank_1` | `vera_rubin_power_ring` | engineering | 0.000, 12.116, 0.000 | 0° |
| `Bank_2` | `vera_rubin_power_ring` | engineering | 0.000, 13.822, 0.000 | 0° |
| `Bank_3` | `vera_rubin_power_ring` | quarters | 0.000, 18.046, 0.000 | 0° |
| `Bank_4` | `vera_rubin_power_ring` | workshop | 0.000, 23.977, 0.000 | 0° |
| `Seat_Copilot` | `vera_rubin_seat_pilot` | cockpit | 1.250, 27.819, 1.400 | 0° |
| `Seat_Pilot` | `vera_rubin_seat_pilot` | cockpit | -1.250, 27.819, 1.400 | 0° |
| `Seat_Rear_L` | `vera_rubin_seat_rear` | cockpit | 1.950, 27.819, -1.050 | 0° |
| `Seat_Rear_R` | `vera_rubin_seat_rear` | cockpit | -1.950, 27.819, -1.050 | 0° |

Plus 50 electronics boxes in the cockpit: `Avionics_<A or B>_<rack 1 to 5>_Box_<1 to 5>`, using `vera_rubin_electronics_a` and `_b`.

- **Seats:** the prop's origin is the point the seat tilts and rolls around, 0.88 m above the floor.
- **Power rings:** segment 1 is the keystone. It comes out first, straight toward the axis; the others then slide around to its gap.
- **Torch and candles** can be taken out whole. The frame, mounts and pipes stay behind in `hotbay`.

## 7. Tanks and volumes

### Tanks

The tanks are **not in the export**: they sit between the decks and the hull, where nobody can ever see them. These are their shapes
and positions in ship space, ready for mass properties. "Outside" is the modelled shape, before walls and insulation.

| Tank | Holds | Outside | Needed | Fill | Mass |
| --- | --- | --- | --- | --- | --- |
| `Tank_Neon` | Liquid neon, 27 K | **262.6 m³** | 243 m³ | 93% | 293 t |
| `Tank_Pellet_Lower` | Fuel pellets | **277.0 m³** | 268 m³ | 97% | 25.7 t |
| `Tank_Pellet_Upper` | Fuel pellets | **239.8 m³** | 232 m³ | 97% | 22.3 t |
| `Tank_RCS_Upper_1` to `_8` | Backup thruster propellant | **1.56 m³** each, 12.5 m³ | not settled | | |
| `Tank_RCS_Lower_1` to `_7` | Backup thruster propellant | **2.07 m³** each, 14.5 m³ | not settled | | |
| **Neon** | | **262.6 m³** | 243 m³ | 93% | 293 t |
| **Pellets, both** | | **516.8 m³** | 500 m³ | 97% | 48 t |
| **RCS, all 15** | | **27.0 m³** | not settled | | |

Needs and masses come from the ship's note. They work out at 1206 kg/m³ for the neon and 96 kg/m³ for the pellet storage, packing and cooling
included. The pellets are split over their two tanks by volume.

**Shapes**

| Tank | Shape | Inner / outer radius | From y | To y | Centre of mass, full |
| --- | --- | --- | --- | --- | --- |
| `Tank_Neon` | Ring | 4.20 / 6.97 m | 17.924 | 20.626 | 0, 19.28, 0 |
| `Tank_Pellet_Lower` | Ring | 4.20 / 6.97 m | 11.928 | 14.777 | 0, 13.35, 0 |
| `Tank_Pellet_Upper` | Ring with a gap of 46.6° around +X, for the cargo door | 4.20 / 6.97 m | 14.827 | 17.661 | **-0.82**, 16.24, 0 |
| `Tank_RCS_Upper_*` | Sphere | radius 0.72 m | 24.453 | 25.893 | 5.35 m from the axis at y = 25.17, azimuth 0, 45, 90, 135, 180, 225, 270, 315 |
| `Tank_RCS_Lower_*` | Sphere | radius 0.79 m | 21.615 | 23.195 | 5.35 m from the axis at y = 22.41, azimuth 0, 45, 90, 135, 180, 225, 315 |

- Every metre of height in a full ring holds **97.2 m³**: 117 t of neon, or 9.3 t of pellets. In the upper pellet tank it's 84.6 m³ and 8.1 t.
- Under thrust the neon settles toward the tail, so its centre of mass is at `y = 17.924 + height / 2`, and it moves aft as the tank drains.
- The upper pellet tank pulls the balance point toward -X, because of its gap: 22.3 t, 0.82 m off the axis.
- The lower RCS row has only seven tanks: the spacewalk airlock runs through its place at azimuth 270.

**What the neon is for**

| Part | Mass | Volume | Height in the ring |
| --- | --- | --- | --- |
| Climb on the candles | 108 t | 90 m³ | 0.92 m |
| Torch | 153.5 t | 127 m³ | 1.31 m |
| Landing on the candles | 31.5 t | 26 m³ | 0.27 m |
| **Full** | 293 t | 243 m³ | 2.50 m |

**Pellets:** 5.88 million of 8.16 g. At 10 a second that is 6.8 days of burning.

**How much wall fits.** What the contents don't need is left for walls, insulation and empty space:

| Tank | Spare | Surface | If it were all wall |
| --- | --- | --- | --- |
| Neon | 19.6 m³ | 384 m² | 5.1 cm all around |
| Pellets | 16.8 m³ | 753 m² | **2.2 cm all around** |

**Open points**

- The pellets are tight: about 2 cm for the wall *and* the insulation of something kept near absolute zero, beside a hot hull.
- What the RCS tanks hold is not settled. The working page puts the hypergolic backup there and lets the main thrusters run on neon. It
  proposes 3 to 5 t for the older ship, which is roughly 3 to 4 m³. These 15 hold 27 m³, so they could be a lot smaller.
- There is no drinking water tank and no waste tank anywhere in the model, only the pipes to the galley and the washroom.

**Small vessels, modelled and in the export** (outside volume, roughly):

| Node | File | Holds | Volume |
| --- | --- | --- | --- |
| `Lithium_Drain_Tank` | `hotbay` | Leaked lithium from the pump trays | 550 L |
| `Oxygen_Cockpit` | `cockpit` | Oxygen for the refuge, five bottles | 5 x 21 L |
| `Gas_Workshop` | `workshop` | Two gas bottles at the bench | 2 x 10 L |
| on each `Pump_Coolant_*` | `engineering` | Argon for the pump's sealed case | 4 x 6 L |

### Interior volumes

16 convex shapes that together are "inside the ship". Neighbours overlap a little, so somebody climbing a ladder or passing an airlock
is always in at least one. To know whether a point is inside, test it against all of them. **Don't add up their sizes:** they overlap.

| Volume | File | m³ | Size (x, y, z) | Centre | What it is |
| --- | --- | --- | --- | --- | --- |
| `VOL_HotBay` | hotbay | 1712.0 | 14.60 x 10.60 x 14.60 | 0.00, 6.10, 0.00 | Everything inside the hull below the bulkhead, engines included. `airless: true` |
| `VOL_Airlock_HotBay` | engineering | 7.0 | 2.47 x 2.32 x 2.47 | -1.27, 13.25, 1.27 | The cabin on the Engineering deck |
| `VOL_Engineering` | engineering | 138.9 | 8.04 x 2.76 x 8.04 | 0.00, 13.47, 0.00 | The deck, wall to wall |
| `VOL_Ladder_HotBay` | engineering | 1.1 | 1.27 x 1.31 x 1.27 | -1.61, 11.76, 1.61 | Shaft through the radiation shield: hot bay to its airlock |
| `VOL_Airlock_Cargo` | cargo | 23.4 | 3.44 x 2.30 x 3.00 | 5.32, 16.23, 0.00 | Passage between the inner doors and the cargo door |
| `VOL_Cargo` | cargo | 138.9 | 8.04 x 2.76 x 8.04 | 0.00, 16.43, 0.00 | The deck, wall to wall |
| `VOL_Ladder_Cargo` | cargo | 0.8 | 1.00 x 0.85 x 1.00 | 0.00, 14.95, -2.38 | Opening in the floor: Engineering to Cargo |
| `VOL_Ladder_Quarters` | quarters | 0.9 | 1.00 x 0.85 x 1.00 | 0.00, 17.92, -2.38 | Opening in the floor: Cargo to Quarters |
| `VOL_Quarters` | quarters | 138.9 | 8.04 x 2.76 x 8.04 | 0.00, 19.40, 0.00 | The deck, wall to wall |
| `VOL_Airlock_EVA` | commons | 16.4 | 2.88 x 2.30 x 4.10 | -0.44, 22.16, 5.22 | Slanted passage from Commons to the spacewalk hatch |
| `VOL_Commons` | commons | 138.9 | 8.04 x 2.76 x 8.04 | 0.00, 22.37, 0.00 | The deck, wall to wall |
| `VOL_Ladder_Commons` | commons | 0.9 | 1.00 x 0.85 x 1.00 | 0.00, 20.88, -2.38 | Opening in the floor: Quarters to Commons |
| `VOL_Ladder_Workshop` | workshop | 0.9 | 1.00 x 0.85 x 1.00 | 0.00, 23.85, -2.38 | Opening in the floor: Commons to Workshop |
| `VOL_Workshop` | workshop | 138.9 | 8.04 x 2.76 x 8.04 | 0.00, 25.33, 0.00 | The deck, wall to wall |
| `VOL_Cockpit` | cockpit | 138.9 | 8.04 x 2.76 x 8.04 | 0.00, 28.30, 0.00 | The deck, wall to wall. The refuge when its hatch is shut |
| `VOL_Ladder_Cockpit` | cockpit | 0.9 | 1.00 x 0.85 x 1.00 | 0.00, 26.81, -2.38 | Opening in the floor: Workshop to Cockpit, closed by `Hatch_Cockpit` |

- The room between walls, floor and ceiling is **136 m³ a deck, 819 m³ in all**, before taking off furniture, power rings and machines. The
  `VOL_` shapes are a little bigger (834 m³ for the six), because they reach slightly into walls, floors and ceilings.
- `VOL_HotBay` is the room up to the hull, engines and all. Most of it is not free space.

**How they connect:**

```
Cockpit
  | VOL_Ladder_Cockpit        pressure hatch
Workshop
  | VOL_Ladder_Workshop       always open
Commons ---- VOL_Airlock_EVA ---- outside
  | VOL_Ladder_Commons        always open
Quarters
  | VOL_Ladder_Quarters       always open
Cargo ------ VOL_Airlock_Cargo ---- outside, or a docked ship
  | VOL_Ladder_Cargo          always open
Engineering
  | VOL_Airlock_HotBay        door, then shield and floor hatch
  | VOL_Ladder_HotBay
HotBay (airless)
```

For air pressure that means: Engineering up to Workshop is one room with one supply of air. Only the cockpit can be shut off. Lose the air
on any other deck, and all five lose it.

## 8. Colliders

86 convex hulls, all in `vera_rubin_hull`. The most complicated has 217 points.

| Name | Count | Height (y) | Most points | What |
| --- | --- | --- | --- | --- |
| `COL_Tail_<azimuth>` | 12 | 0.1 to 1.0 | 28 | Underside, open in the middle for the torch bell |
| `COL_Hull_A_<azimuth>` | 12 | 0.7 to 4.1 | 58 | Hull plates |
| `COL_Hull_B_<azimuth>` | 14 | 4.1 to 17.4 | 21 | Hull plates |
| `COL_Hull_C_<azimuth>` | 15 | 17.4 to 23.6 | 48 | Hull plates |
| `COL_Hull_D_<azimuth>` | 12 | 23.6 to 29.9 | 58 | Hull plates |
| `COL_Nose` | 1 | 29.9 to 37.8 | 217 | One solid piece above the cockpit |
| On moving parts | 20 | -2.5 to 29.7 | 67 | Legs (outer, inner, foot), fins and flaps. **Each is a child of its part**, so it moves along |

- Plates are 30° wide and named after the azimuth of their middle: `COL_Hull_B_090`.
- The two plates with a doorway are split into `_Below`, `_Above`, `_Left` and `_Right`. They leave the cargo door
  (azimuth 0, 3.0 x 2.3 m) and the spacewalk hatch (azimuth 270, 2.04 x 2.3 m) open.
- **The doors themselves have no collider**, and neither do thruster clusters, docking collar or tail doors.
- Plates reach at least 35 cm inward, and further in the middle, because a flat back can't follow a round hull. They stay clear of every deck.
- Inside, use the drawn triangles, as you do now, except for `cargo_rollers`: that file is only for show.

Tested with a person 1.8 m tall and 0.6 m wide: walks out through both doors, climbs both ladders, and touches nothing.

## 9. Moving parts

`axis` is in the node's own space, and a positive value moves along it, or turns around it by the right-hand rule. The node's origin is the
real pivot. Limits are measured from the part's zero, which is shut, stowed or upright.

> **Watch out: the exported pose is not zero everywhere.** She is exported standing on the pad: legs out, tail fins out with their slot doors
> open, and the tail doors under the candles open. Those nodes already sit at their **maximum**. To get to a value `v`, move them by
> `v - max` from where they are. Everything else is exported at 0.

> **The feet need help.** `Leg_n_Outer`, `Leg_n_Inner` and `Leg_n_Foot` are not children of each other. Inner and outer each slide by
> their own distance from the hull. The foot has only its ankle hinge, so the game has to carry it along with `Leg_n_Inner`.

A hand wheel's 360° is only a placeholder: decide yourself how many turns a wheel takes.

**Ship files**

| Node | Joint | Axis | Range | Exported at | Child of |
| --- | --- | --- | --- | --- | --- |
| `Dock_Clamp_01` | hinge | `-Z` | 0 to 90° | 0 |  |
| `Dock_Clamp_02` | hinge | `-Z` | 0 to 90° | 0 |  |
| `Dock_Clamp_03` | hinge | `-Z` | 0 to 90° | 0 |  |
| `Dock_Clamp_04` | hinge | `-Z` | 0 to 90° | 0 |  |
| `Dock_Clamp_05` | hinge | `-Z` | 0 to 90° | 0 |  |
| `Dock_Clamp_06` | hinge | `-Z` | 0 to 90° | 0 |  |
| `Dock_Clamp_07` | hinge | `-Z` | 0 to 90° | 0 |  |
| `Dock_Clamp_08` | hinge | `-Z` | 0 to 90° | 0 |  |
| `Dock_Clamp_09` | hinge | `-Z` | 0 to 90° | 0 |  |
| `Dock_Clamp_10` | hinge | `-Z` | 0 to 90° | 0 |  |
| `Dock_Collar` | slide | `+X` | 0 to 0.35 m | 0 |  |
| `Door_Cargo` | slide | `+Y` | 0 to 2.42 m | 0 |  |
| `Door_EVA` | hinge | `-Y` | 0 to 110° | 0 |  |
| `Fin_1` | slide | `+X` | 0 to 3 m | **at its maximum** |  |
| `Fin_1_Door` | slide | `-Z` | 0 to 0.5 m | **at its maximum** |  |
| `Fin_2` | slide | `+X` | 0 to 3 m | **at its maximum** |  |
| `Fin_2_Door` | slide | `-Z` | 0 to 0.5 m | **at its maximum** |  |
| `Fin_3` | slide | `+X` | 0 to 3 m | **at its maximum** |  |
| `Fin_3_Door` | slide | `-Z` | 0 to 0.5 m | **at its maximum** |  |
| `Fin_4` | slide | `+X` | 0 to 3 m | **at its maximum** |  |
| `Fin_4_Door` | slide | `-Z` | 0 to 0.5 m | **at its maximum** |  |
| `Flap_1` | hinge | `+X` | -50 to 50° | 0 |  |
| `Flap_2` | hinge | `+X` | -50 to 50° | 0 |  |
| `Flap_3` | hinge | `+X` | -50 to 50° | 0 |  |
| `Flap_4` | hinge | `+X` | -50 to 50° | 0 |  |
| `Leg_1_Foot` | hinge | `-Z` | 0 to 10.69° | **at its maximum** |  |
| `Leg_1_Inner` | slide | `+Y` | 0 to 4.07 m | **at its maximum** |  |
| `Leg_1_Outer` | slide | `+Y` | 0 to 2.1 m | **at its maximum** |  |
| `Leg_2_Foot` | hinge | `-Z` | 0 to 10.69° | **at its maximum** |  |
| `Leg_2_Inner` | slide | `+Y` | 0 to 4.07 m | **at its maximum** |  |
| `Leg_2_Outer` | slide | `+Y` | 0 to 2.1 m | **at its maximum** |  |
| `Leg_3_Foot` | hinge | `-Z` | 0 to 10.69° | **at its maximum** |  |
| `Leg_3_Inner` | slide | `+Y` | 0 to 4.07 m | **at its maximum** |  |
| `Leg_3_Outer` | slide | `+Y` | 0 to 2.1 m | **at its maximum** |  |
| `Leg_4_Foot` | hinge | `-Z` | 0 to 10.69° | **at its maximum** |  |
| `Leg_4_Inner` | slide | `+Y` | 0 to 4.07 m | **at its maximum** |  |
| `Leg_4_Outer` | slide | `+Y` | 0 to 2.1 m | **at its maximum** |  |
| `Airlock_HotBay_Shield` | slide | `+Z` | 0 to 1.05 m | 0 |  |
| `Door_Candle_A_L_Carriage` | hinge | `-Y` | 0 to 11.2° | **at its maximum** |  |
| `Door_Candle_A_L` | slide | `+Y` | 0 to 0.18 m | **at its maximum** | `Door_Candle_A_L_Carriage` |
| `Door_Candle_A_L_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Door_Candle_A_L_Carriage` |
| `Door_Candle_A_R_Carriage` | hinge | `+Y` | 0 to 11.2° | **at its maximum** |  |
| `Door_Candle_A_R` | slide | `+Y` | 0 to 0.18 m | **at its maximum** | `Door_Candle_A_R_Carriage` |
| `Door_Candle_A_R_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Door_Candle_A_R_Carriage` |
| `Door_Candle_B_L_Carriage` | hinge | `-Y` | 0 to 11.2° | **at its maximum** |  |
| `Door_Candle_B_L` | slide | `+Y` | 0 to 0.18 m | **at its maximum** | `Door_Candle_B_L_Carriage` |
| `Door_Candle_B_L_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Door_Candle_B_L_Carriage` |
| `Door_Candle_B_R_Carriage` | hinge | `+Y` | 0 to 11.2° | **at its maximum** |  |
| `Door_Candle_B_R` | slide | `+Y` | 0 to 0.18 m | **at its maximum** | `Door_Candle_B_R_Carriage` |
| `Door_Candle_B_R_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Door_Candle_B_R_Carriage` |
| `Door_Candle_C_L_Carriage` | hinge | `-Y` | 0 to 11.2° | **at its maximum** |  |
| `Door_Candle_C_L` | slide | `+Y` | 0 to 0.18 m | **at its maximum** | `Door_Candle_C_L_Carriage` |
| `Door_Candle_C_L_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Door_Candle_C_L_Carriage` |
| `Door_Candle_C_R_Carriage` | hinge | `+Y` | 0 to 11.2° | **at its maximum** |  |
| `Door_Candle_C_R` | slide | `+Y` | 0 to 0.18 m | **at its maximum** | `Door_Candle_C_R_Carriage` |
| `Door_Candle_C_R_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Door_Candle_C_R_Carriage` |
| `Door_Candle_D_L_Carriage` | hinge | `-Y` | 0 to 11.2° | **at its maximum** |  |
| `Door_Candle_D_L` | slide | `+Y` | 0 to 0.18 m | **at its maximum** | `Door_Candle_D_L_Carriage` |
| `Door_Candle_D_L_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Door_Candle_D_L_Carriage` |
| `Door_Candle_D_R_Carriage` | hinge | `+Y` | 0 to 11.2° | **at its maximum** |  |
| `Door_Candle_D_R` | slide | `+Y` | 0 to 0.18 m | **at its maximum** | `Door_Candle_D_R_Carriage` |
| `Door_Candle_D_R_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Door_Candle_D_R_Carriage` |
| `Leg_1_Release_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Leg_1_Mount` |
| `Leg_2_Release_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Leg_2_Mount` |
| `Leg_3_Release_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Leg_3_Mount` |
| `Leg_4_Release_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Leg_4_Mount` |
| `Airlock_HotBay_Door` | hinge | `+Y` | 0 to 105° | 0 | `Airlock_HotBay` |
| `Airlock_HotBay_Door_Wheel_In` | hinge | `+Y` | 0 to 360° | 0 | `Airlock_HotBay_Door` |
| `Airlock_HotBay_Door_Wheel_Out` | hinge | `+Y` | 0 to 360° | 0 | `Airlock_HotBay_Door` |
| `Airlock_HotBay_Hatch` | hinge | `+X` | 0 to 95° | 0 | `Airlock_HotBay` |
| `Airlock_HotBay_Hatch_Wheel_Top` | hinge | `+Y` | 0 to 360° | 0 | `Airlock_HotBay_Hatch` |
| `Airlock_HotBay_Hatch_Wheel_Under` | hinge | `+Y` | 0 to 360° | 0 | `Airlock_HotBay_Hatch` |
| `Airlock_HotBay_Valve_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Airlock_HotBay` |
| `Locker_Suits_HotBay_Door_1` | hinge | `-Y` | 0 to 110° | 0 | `Locker_Suits_HotBay` |
| `Locker_Suits_HotBay_Door_2` | hinge | `-Y` | 0 to 110° | 0 | `Locker_Suits_HotBay` |
| `Pump_Coolant_1_Panel` | hinge | `+Y` | 0 to 100° | 0 | `Pump_Coolant_1` |
| `Pump_Coolant_2_Panel` | hinge | `+Y` | 0 to 100° | 0 | `Pump_Coolant_2` |
| `Pump_Coolant_3_Panel` | hinge | `+Y` | 0 to 100° | 0 | `Pump_Coolant_3` |
| `Pump_Coolant_4_Panel` | hinge | `+Y` | 0 to 100° | 0 | `Pump_Coolant_4` |
| `Desk_Cargo_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Desk_Cargo` |
| `Desk_Cargo_Door_2` | hinge | `+Y` | 0 to 100° | 0 | `Desk_Cargo` |
| `Door_Cargo_Inner_L` | hinge | `+Y` | 0 to 23.4° | 0 | `Passage_Cargo` |
| `Door_Cargo_Inner_L_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Door_Cargo_Inner_L` |
| `Door_Cargo_Inner_R` | hinge | `-Y` | 0 to 23.4° | 0 | `Passage_Cargo` |
| `Door_Cargo_Inner_R_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Door_Cargo_Inner_R` |
| `Winch_Cargo_Hook` | slide | `+X` | 0 to 9.6 m | 0 | `Winch_Cargo` |
| `Cabin_1_Desk` | hinge | `-X` | 0 to 90° | 0 | `Cabin_1` |
| `Cabin_1_Door` | hinge | `+Y` | 0 to 88° | 0 | `Cabin_1` |
| `Cabin_1_Locker_Low` | hinge | `-Y` | 0 to 95° | 0 | `Cabin_1` |
| `Cabin_1_Locker_Tall` | hinge | `-Y` | 0 to 95° | 0 | `Cabin_1` |
| `Cabin_1_Step` | hinge | `-X` | 0 to 90° | 0 | `Cabin_1` |
| `Cabin_2_Desk` | hinge | `-X` | 0 to 90° | 0 | `Cabin_2` |
| `Cabin_2_Door` | hinge | `+Y` | 0 to 88° | 0 | `Cabin_2` |
| `Cabin_2_Locker_Low` | hinge | `-Y` | 0 to 95° | 0 | `Cabin_2` |
| `Cabin_2_Locker_Tall` | hinge | `-Y` | 0 to 95° | 0 | `Cabin_2` |
| `Cabin_2_Step` | hinge | `-X` | 0 to 90° | 0 | `Cabin_2` |
| `Cabin_3_Desk` | hinge | `-X` | 0 to 90° | 0 | `Cabin_3` |
| `Cabin_3_Door` | hinge | `+Y` | 0 to 88° | 0 | `Cabin_3` |
| `Cabin_3_Locker_Low` | hinge | `-Y` | 0 to 95° | 0 | `Cabin_3` |
| `Cabin_3_Locker_Tall` | hinge | `-Y` | 0 to 95° | 0 | `Cabin_3` |
| `Cabin_3_Step` | hinge | `-X` | 0 to 90° | 0 | `Cabin_3` |
| `Cabin_4_Desk` | hinge | `-X` | 0 to 90° | 0 | `Cabin_4` |
| `Cabin_4_Door` | hinge | `+Y` | 0 to 88° | 0 | `Cabin_4` |
| `Cabin_4_Locker_Low` | hinge | `-Y` | 0 to 95° | 0 | `Cabin_4` |
| `Cabin_4_Locker_Tall` | hinge | `-Y` | 0 to 95° | 0 | `Cabin_4` |
| `Cabin_4_Step` | hinge | `-X` | 0 to 90° | 0 | `Cabin_4` |
| `Storm_Stores_A_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Storm_Stores_A` |
| `Storm_Stores_A_Door_2` | hinge | `+Y` | 0 to 100° | 0 | `Storm_Stores_A` |
| `Storm_Stores_A_Door_3` | hinge | `+Y` | 0 to 100° | 0 | `Storm_Stores_A` |
| `Storm_Stores_A_Door_4` | hinge | `+Y` | 0 to 100° | 0 | `Storm_Stores_A` |
| `Storm_Stores_A_Door_5` | hinge | `+Y` | 0 to 100° | 0 | `Storm_Stores_A` |
| `Storm_Stores_B_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Storm_Stores_B` |
| `Storm_Stores_B_Door_2` | hinge | `+Y` | 0 to 100° | 0 | `Storm_Stores_B` |
| `Storm_Stores_B_Door_3` | hinge | `+Y` | 0 to 100° | 0 | `Storm_Stores_B` |
| `Storm_Stores_B_Door_4` | hinge | `+Y` | 0 to 100° | 0 | `Storm_Stores_B` |
| `Storm_Stores_B_Door_5` | hinge | `+Y` | 0 to 100° | 0 | `Storm_Stores_B` |
| `Washroom_Quarters_Door` | hinge | `+Y` | 0 to 88° | 0 | `Washroom_Quarters` |
| `Washroom_Quarters_Store_Door_1` | hinge | `+Y` | 0 to 80° | 0 | `Washroom_Quarters_Store` |
| `Washroom_Quarters_Store_Door_2` | hinge | `+Y` | 0 to 80° | 0 | `Washroom_Quarters_Store` |
| `Airlock_EVA_Door` | hinge | `+Y` | 0 to 95° | 0 | `Airlock_EVA` |
| `Airlock_EVA_Door_Wheel_In` | hinge | `+Y` | 0 to 360° | 0 | `Airlock_EVA_Door` |
| `Airlock_EVA_Door_Wheel_Out` | hinge | `+Y` | 0 to 360° | 0 | `Airlock_EVA_Door` |
| `Galley_Commons_Base_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Galley_Commons_Base_Door_2` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Galley_Commons_Base_Door_3` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Galley_Commons_Base_Door_4` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Galley_Commons_Base_Door_5` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Galley_Commons_Base_Door_6` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Galley_Commons_Cold_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Galley_Commons_Dry_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Galley_Commons_Oven` | hinge | `+Z` | 0 to 85° | 0 | `Galley_Commons` |
| `Galley_Commons_Wall_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Galley_Commons_Wall_Door_2` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Galley_Commons_Wall_Door_3` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Galley_Commons_Wall_Door_4` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Galley_Commons_Wall_Door_5` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Galley_Commons_Wall_Door_6` | hinge | `+Y` | 0 to 100° | 0 | `Galley_Commons` |
| `Locker_Suits_EVA_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Locker_Suits_EVA` |
| `Locker_Suits_EVA_Door_2` | hinge | `+Y` | 0 to 100° | 0 | `Locker_Suits_EVA` |
| `Medical_Commons_Door` | hinge | `+Y` | 0 to 100° | 0 | `Medical_Commons` |
| `Sideboard_Commons_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Sideboard_Commons` |
| `Sideboard_Commons_Door_2` | hinge | `+Y` | 0 to 100° | 0 | `Sideboard_Commons` |
| `Sideboard_Commons_Door_3` | hinge | `+Y` | 0 to 100° | 0 | `Sideboard_Commons` |
| `Sideboard_Commons_Door_4` | hinge | `+Y` | 0 to 100° | 0 | `Sideboard_Commons` |
| `Trainer_Commons_Bench` | hinge | `+Z` | 0 to 90° | 0 | `Trainer_Commons` |
| `Trainer_Commons_Bench_Leg` | hinge | `-Z` | 0 to 90° | 0 | `Trainer_Commons_Bench` |
| `Hoist_Workshop_Trolley` | slide | `-X` | 0 to 4 m | 0 | `Hoist_Workshop` |
| `Hoist_Workshop_Trolley_Hook` | slide | `-Y` | 0 to 13.36 m | 0 | `Hoist_Workshop_Trolley` |
| `Stand_Workshop_Turntable` | hinge | `+Y` | 0 to 360° | 0 | `Stand_Workshop` |
| `Stand_Workshop_Turntable_Cradle` | hinge | `-Z` | 0 to 360° | 0 | `Stand_Workshop_Turntable` |
| `Stores_Workshop_A_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Workshop_A` |
| `Stores_Workshop_A_Door_2` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Workshop_A` |
| `Stores_Workshop_A_Door_3` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Workshop_A` |
| `Stores_Workshop_A_Door_4` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Workshop_A` |
| `Stores_Workshop_B_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Workshop_B` |
| `Stores_Workshop_B_Door_2` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Workshop_B` |
| `Stores_Workshop_B_Door_3` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Workshop_B` |
| `Stores_Workshop_B_Door_4` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Workshop_B` |
| `Stores_Workshop_B_Door_5` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Workshop_B` |
| `Mill_Workshop_Door` | hinge | `+Y` | 0 to 100° | 0 | `Mill_Workshop` |
| `Printer_Workshop_Door` | hinge | `+Y` | 0 to 100° | 0 | `Printer_Workshop` |
| `Console_Cockpit_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Console_Cockpit` |
| `Console_Cockpit_Door_2` | hinge | `+Y` | 0 to 100° | 0 | `Console_Cockpit` |
| `Console_Cockpit_Door_3` | hinge | `+Y` | 0 to 100° | 0 | `Console_Cockpit` |
| `Console_Cockpit_Door_4` | hinge | `+Y` | 0 to 100° | 0 | `Console_Cockpit` |
| `Console_Cockpit_Door_5` | hinge | `+Y` | 0 to 100° | 0 | `Console_Cockpit` |
| `Console_Cockpit_Door_6` | hinge | `+Y` | 0 to 100° | 0 | `Console_Cockpit` |
| `Hatch_Cockpit` | hinge | `-X` | 0 to 100° | 0 | `Hatch_Cockpit_Seat` |
| `Hatch_Cockpit_Bolts_L` | slide | `-X` | 0 to 0.05 m | 0 | `Hatch_Cockpit` |
| `Hatch_Cockpit_Bolts_R` | slide | `-X` | 0 to 0.05 m | 0 | `Hatch_Cockpit` |
| `Hatch_Cockpit_Wheel` | hinge | `+Y` | 0 to 270° | 0 | `Hatch_Cockpit` |
| `Stores_Cockpit_High_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Cockpit` |
| `Stores_Cockpit_High_Door_2` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Cockpit` |
| `Stores_Cockpit_High_Door_3` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Cockpit` |
| `Stores_Cockpit_Low_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Cockpit` |
| `Stores_Cockpit_Low_Door_2` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Cockpit` |
| `Stores_Cockpit_Low_Door_3` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Cockpit` |
| `Stores_Cockpit_O2_Door_1` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Cockpit_O2` |
| `Stores_Cockpit_O2_Door_2` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Cockpit_O2` |
| `Stores_Cockpit_O2_Door_3` | hinge | `+Y` | 0 to 100° | 0 | `Stores_Cockpit_O2` |

**`vera_rubin_candle`** (each copy)

| Node | Joint | Axis | Range | Exported at | Child of |
| --- | --- | --- | --- | --- | --- |
| `Candle_Gimbal_Ring` | hinge | `+Z` | -5 to 5° | 0 | `Candle_Gimbal` |
| `Nozzle` | hinge | `+X` | -5 to 5° | 0 | `Candle_Gimbal_Ring` |

**`vera_rubin_seat_pilot`** (each copy)

| Node | Joint | Axis | Range | Exported at | Child of |
| --- | --- | --- | --- | --- | --- |
| `Seat_Frame` | slide | `-Y` | 0 to 0.13 m | 0 | `Seat` |
| `Seat_Cradle` | hinge | `-Z` | -30 to 30° | 0 | `Seat_Frame` |
| `Seat_Couch` | hinge | `+X` | -64 to 5° | 0 | `Seat_Cradle` |
| `Seat_Arm_L` | hinge | `-X` | 0 to 80° | 0 | `Seat_Couch` |
| `Seat_Throttle` | slide | `-Z` | 0 to 0.1 m | 0 | `Seat_Arm_L` |
| `Seat_Arm_R` | hinge | `-X` | 0 to 80° | 0 | `Seat_Couch` |
| `Seat_Stick_Gimbal` | hinge | `-Z` | -14 to 14° | 0 | `Seat_Arm_R` |
| `Seat_Stick` | hinge | `+X` | -14 to 14° | 0 | `Seat_Stick_Gimbal` |
| `Seat_Footrest` | slide | `-Z` | -0.04 to 0.1 m | 0 | `Seat_Couch` |
| `Seat_Headrest` | slide | `-Z` | -0.03 to 0.1 m | 0 | `Seat_Couch` |
| `Seat_Screens` | hinge | `+Y` | 0 to 125° | 0 | `Seat_Couch` |
| `Seat_Cradle_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Seat_Cradle` |
| `Seat_Frame_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Seat_Frame` |
| `Seat_Dome` | hinge | `+X` | -64 to 0° | 0 | `Seat_Dome_Rails` |

**`vera_rubin_seat_rear`** (each copy)

| Node | Joint | Axis | Range | Exported at | Child of |
| --- | --- | --- | --- | --- | --- |
| `Seat_Frame` | slide | `-Y` | 0 to 0.13 m | 0 | `Seat` |
| `Seat_Cradle` | hinge | `-Z` | -30 to 30° | 0 | `Seat_Frame` |
| `Seat_Couch` | hinge | `+X` | -64 to 5° | 0 | `Seat_Cradle` |
| `Seat_Arm_L` | hinge | `-X` | 0 to 80° | 0 | `Seat_Couch` |
| `Seat_Arm_R` | hinge | `-X` | 0 to 80° | 0 | `Seat_Couch` |
| `Seat_Footrest` | slide | `-Z` | -0.04 to 0.1 m | 0 | `Seat_Couch` |
| `Seat_Headrest` | slide | `-Z` | -0.03 to 0.1 m | 0 | `Seat_Couch` |
| `Seat_Screens` | hinge | `+Y` | 0 to 125° | 0 | `Seat_Couch` |
| `Seat_Cradle_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Seat_Cradle` |
| `Seat_Frame_Wheel` | hinge | `+Y` | 0 to 360° | 0 | `Seat_Frame` |

The torch, power rings and electronics have no joints.

## 10. Sequences and interlocks

What has to happen in which order, and why. The meshes don't enforce any of it.

**Tail doors** (before a candle fires). Open: lift the doors 0.18 m, *then* turn the carriages 11.2°. Shut: the reverse. Turning before
lifting drags them through the heat shield.

**Hot bay airlock.** Going down: shut the door, let the air out, slide the shield block aside, open the floor hatch. Coming up: shut the hatch,
slide the shield back, let the air in, open the door. Air pressure holds both the door and the hatch shut, so neither may open against
a difference. The shield block carries the last rungs of the ladder.

**Spacewalk airlock.** Never the inner door (`Airlock_EVA_Door`) and the outer hatch (`Door_EVA`) at once, unless both sides have the same pressure.

**Cargo airlock.** `Door_Cargo_Inner_L` and `_R` roll aside around the ship's axis. `Door_Cargo` slides up 2.42 m behind the skin. Docked to a
ship or a station with air, both may stay open.

**Docking.** Open the cargo door, push `Dock_Collar` out, then turn the `Dock_Clamp_*`.

**Cockpit hatch.** Pull both bolts back 5 cm, then open the lid. If the decks below lose air, the cockpit's pressure holds it shut.

**Legs and fins.** Open the slot doors before a fin slides out. Turn the ankle only when the foot is well clear of the tail, after about 30%
of the travel.

**Seats.** To board: dome up, screens aside, armrests up. For a burn, the couch tilts back to -64° so the push comes from behind. The dome
copies the couch's tilt, but never goes past 0, and it follows neither the roll nor the crash stroke.

**Candle swap.** Gimbal and nozzle come out first, straight along the nozzle. Then the hull panel, then the candle slides outward.

**Torch.** Lasers slide out toward the walkway. The bell drops out of the tail with coils 3 and 4, then coils 2 and 1.

## 11. Screens and controls

All of them are black and unlit, with UVs from 0 to 1 across the whole surface. The frame around them is a separate mesh. There are no
modelled buttons or switches anywhere: `Controls_*` panels are where they belong.

| `screen` | Node | File | Kind | Shape |
| --- | --- | --- | --- | --- |
| `airlock_hotbay_in_controls` | `Controls_Airlock_HotBay_In` | engineering | controls | flat |
| `airlock_hotbay_out_controls` | `Controls_Airlock_HotBay_Out` | engineering | controls | flat |
| `breakers_a_controls` | `Controls_Breakers_A` | engineering | controls | flat |
| `breakers_b_controls` | `Controls_Breakers_B` | engineering | controls | flat |
| `engineering_coolant_controls` | `Controls_Engineering_Coolant` | engineering | controls | flat |
| `engineering_fuel_controls` | `Controls_Engineering_Fuel` | engineering | controls | flat |
| `engineering_hotbay_controls` | `Controls_Engineering_Hotbay` | engineering | controls | flat |
| `engineering_power_controls` | `Controls_Engineering_Power` | engineering | controls | flat |
| `engineering_torch_controls` | `Controls_Engineering_Torch` | engineering | controls | flat |
| `airlock_hotbay_in` | `Screen_Airlock_HotBay_In` | engineering | display | flat |
| `airlock_hotbay_out` | `Screen_Airlock_HotBay_Out` | engineering | display | flat |
| `engineering_coolant` | `Screen_Engineering_Coolant` | engineering | display | flat |
| `engineering_fuel` | `Screen_Engineering_Fuel` | engineering | display | flat |
| `engineering_hotbay` | `Screen_Engineering_Hotbay` | engineering | display | flat |
| `engineering_power` | `Screen_Engineering_Power` | engineering | display | flat |
| `engineering_torch` | `Screen_Engineering_Torch` | engineering | display | flat |
| `airlock_cargo_in_controls` | `Controls_Airlock_Cargo_In` | cargo | controls | flat |
| `airlock_cargo_out_controls` | `Controls_Airlock_Cargo_Out` | cargo | controls | flat |
| `cargo_controls` | `Controls_Cargo` | cargo | controls | flat |
| `airlock_cargo_in` | `Screen_Airlock_Cargo_In` | cargo | display | flat |
| `airlock_cargo_out` | `Screen_Airlock_Cargo_Out` | cargo | display | flat |
| `cargo` | `Screen_Cargo` | cargo | display | flat |
| `cabin_1_controls` | `Controls_Cabin_1` | quarters | controls | flat |
| `cabin_2_controls` | `Controls_Cabin_2` | quarters | controls | flat |
| `cabin_3_controls` | `Controls_Cabin_3` | quarters | controls | flat |
| `cabin_4_controls` | `Controls_Cabin_4` | quarters | controls | flat |
| `cabin_1` | `Screen_Cabin_1` | quarters | display | flat |
| `cabin_2` | `Screen_Cabin_2` | quarters | display | flat |
| `cabin_3` | `Screen_Cabin_3` | quarters | display | flat |
| `cabin_4` | `Screen_Cabin_4` | quarters | display | flat |
| `quarters_storm` | `Screen_Quarters_Storm` | quarters | display | flat |
| `airlock_eva_in_controls` | `Controls_Airlock_EVA_In` | commons | controls | flat |
| `airlock_eva_out_controls` | `Controls_Airlock_EVA_Out` | commons | controls | flat |
| `airlock_eva_in` | `Screen_Airlock_EVA_In` | commons | display | flat |
| `airlock_eva_out` | `Screen_Airlock_EVA_Out` | commons | display | flat |
| `commons_wall` | `Screen_Commons_Wall` | commons | display | flat |
| `mill_workshop_controls` | `Controls_Mill_Workshop` | workshop | controls | flat |
| `printer_workshop_controls` | `Controls_Printer_Workshop` | workshop | controls | flat |
| `workshop_controls` | `Controls_Workshop` | workshop | controls | flat |
| `workshop` | `Screen_Workshop` | workshop | display | flat |
| `cockpit_chart` | `Screen_Cockpit_Chart` | cockpit | display | **round** |
| `cockpit_hatch` | `Controls_Cockpit_Hatch` | cockpit | controls | flat |
| `cockpit_status` | `Screen_Cockpit_Status` | cockpit | display | flat |
| `seat_l_controls` | `Controls_Seat_L` | seat_pilot, x2 | controls | flat |
| `seat_l_side_controls` | `Controls_Seat_Side_L` | seat_pilot, x2 | controls | flat |
| `seat_r_controls` | `Controls_Seat_R` | seat_pilot, x2 | controls | flat |
| `seat_r_side_controls` | `Controls_Seat_Side_R` | seat_pilot, x2 | controls | flat |
| `seat_centre` | `Screen_Seat_Centre` | seat_pilot, x2 | display | flat |
| `seat_left` | `Screen_Seat_Left` | seat_pilot, x2 | display | flat |
| `seat_right` | `Screen_Seat_Right` | seat_pilot, x2 | display | flat |
| `seat_dome` | `Screen_Seat_Dome` | seat_pilot, x2 | display | **curved** |
| `seat_l_controls` | `Controls_Seat_L` | seat_rear, x2 | controls | flat |
| `seat_l_side_controls` | `Controls_Seat_Side_L` | seat_rear, x2 | controls | flat |
| `seat_r_controls` | `Controls_Seat_R` | seat_rear, x2 | controls | flat |
| `seat_r_side_controls` | `Controls_Seat_Side_R` | seat_rear, x2 | controls | flat |
| `seat_centre` | `Screen_Seat_Centre` | seat_rear, x2 | display | flat |

- **View dome:** 120° wide and 60° high, seen from the pilot's eye 0.9 m away. The UVs are even in *angle*: u runs with azimuth, v with elevation. So a
  camera at `eye` can be drawn onto it without distortion. The `eye` extra gives that point.
- **Chart table:** a disc, with 0 to 1 across the square around it.
- Names repeat in all four seats: add the marker's name.

## 12. Materials and textures

34 materials from 9 texture sets. All but one set tile, and a material is a set times a flat colour, so changing `baseColorFactor`
repaints it. The exception is `box`: one unique layout for both kinds of electronics box, used by `VR_Electronics` alone.

| Material | Texture set | Colour (linear) | Roughness | Files | Notes |
| --- | --- | --- | --- | --- | --- |
| `VR_Armour` | ceramic | 0.270, 0.285, 0.300 | 1.00 | 12 |  |
| `VR_Bell` | cc | 0.060, 0.058, 0.056 | 1.00 | 1 | glows when hot, see section 13 |
| `VR_Bell_Lip` | metal | 0.800, 0.620, 0.360 | 0.90 | 2 |  |
| `VR_Copper` | metal | 0.860, 0.420, 0.240 | 0.85 | 6 |  |
| `VR_Cryo_Jacket` | metal | 0.900, 0.910, 0.940 | 0.60 | 9 |  |
| `VR_Electronics` | box | 1.000, 1.000, 1.000 | 1.00 | 2 |  |
| `VR_Engine` | metal | 0.520, 0.470, 0.420 | 0.95 | 9 |  |
| `VR_Fabric_Rug` | fabric | 0.400, 0.170, 0.070 | 1.00 | 1 |  |
| `VR_Fabric_Seat` | fabric | 0.075, 0.185, 0.125 | 1.00 | 6 |  |
| `VR_Fabric_Wall` | fabric | 0.920, 0.750, 0.540 | 1.00 | 2 |  |
| `VR_Floor_Soft` | fabric | 0.095, 0.070, 0.052 | 1.00 | 3 |  |
| `VR_Frame` | metal | 0.620, 0.620, 0.620 | 1.00 | 14 |  |
| `VR_Grating` | grate | 0.500, 0.510, 0.530 | 1.00 | 1 | `MASK`, double-sided |
| `VR_Lamp_Go` | ceramic | 0.030, 0.300, 0.100 | 0.60 | 1 | lit, strength 3 |
| `VR_Lamp_Stop` | ceramic | 0.350, 0.030, 0.020 | 0.60 | 1 | lit, strength 3 |
| `VR_Light` | ceramic | 0.900, 0.900, 0.880 | 1.00 | 3 | lit, strength 6 |
| `VR_Light_Warm` | ceramic | 0.900, 0.860, 0.780 | 1.00 | 3 | lit, strength 4 |
| `VR_Mark_A` | ceramic | 0.850, 0.300, 0.030 | 0.80 | 10 |  |
| `VR_Mark_B` | ceramic | 0.040, 0.220, 0.620 | 0.80 | 7 |  |
| `VR_Mark_Release` | ceramic | 0.620, 0.030, 0.020 | 0.80 | 9 |  |
| `VR_Moving` | metal | 0.400, 0.410, 0.430 | 1.00 | 14 |  |
| `VR_Nozzle` | cc | 0.070, 0.066, 0.062 | 1.00 | 1 | glows when hot, see section 13 |
| `VR_Optics` | ceramic | 0.030, 0.050, 0.090 | 0.15 | 6 |  |
| `VR_Paint_Dark` | ceramic | 0.040, 0.046, 0.054 | 1.00 | 1 |  |
| `VR_Paint_Warm` | ceramic | 0.740, 0.600, 0.420 | 1.00 | 3 |  |
| `VR_Planks` | plank | 0.440, 0.235, 0.115 | 1.00 | 1 |  |
| `VR_Registry` | ceramic | 1.000, 0.985, 0.950 | 1.00 | 12 |  |
| `VR_Screen` | ceramic | 0.000, 0.000, 0.000 | 0.30 | 9 | no normal map |
| `VR_Sensor_Dome` | ceramic | 0.022, 0.024, 0.030 | 0.45 | 1 |  |
| `VR_Skin_Hot` | cc | 0.085, 0.086, 0.090 | 1.00 | 1 | glows when hot, see section 13 |
| `VR_Structure` | cc | 0.050, 0.050, 0.050 | 1.00 | 10 |  |
| `VR_Tail_Shield` | cc | 0.055, 0.054, 0.053 | 1.00 | 3 |  |
| `VR_Tread` | tread | 0.420, 0.430, 0.450 | 1.00 | 6 |  |
| `VR_Wood` | wood | 0.500, 0.265, 0.125 | 1.00 | 5 |  |

| Set | Pixels | One tile covers | Images |
| --- | --- | --- | --- |
| box | 1024 | doesn't tile | `box_base_color.png`, `box_normal_half.png`, `box_orm.png` |
| cc | 2048 | 2 m | `cc_base_color.png`, `cc_glow.png`, `cc_normal_half.png`, `cc_orm.png` |
| ceramic | 2048 | 2 m | `ceramic_base_color.png`, `ceramic_normal_half.png`, `ceramic_orm.png` |
| fabric | 1024 | 0.5 m | `fabric_base_color.png`, `fabric_normal_half.png`, `fabric_orm.png` |
| grate | 1024 | 0.5 m | `grate_base_color.png`, `grate_normal_half.png`, `grate_orm.png` |
| metal | 1024 | 1 m | `metal_base_color.png`, `metal_normal_half.png`, `metal_orm.png` |
| plank | 1024 | 1 m | `plank_base_color.png`, `plank_normal_half.png`, `plank_orm.png` |
| tread | 1024 | 0.5 m | `tread_base_color.png`, `tread_normal_half.png`, `tread_orm.png` |
| wood | 1024 | 1 m | `wood_base_color.png`, `wood_normal_half.png`, `wood_orm.png` |

- Uncompressed with mipmaps, all images together take about **261 MiB**, if each is loaded once.
- `orm` images carry roughness in green and metallic in blue. Red holds the texture's own occlusion, but no material uses it.
- Normal maps are OpenGL style (+Y green) and stored at **half slope**, because the engine doubles their strength.
- One UV map, tiling, well outside 0 to 1. Only screens, control panels and electronics boxes stay inside.
- **Gratings** (`VR_Grating`): the only cut-out and the only double-sided material. No `alphaCutoff` in the file means 0.5. The shadow pass needs the same
  cut-out, the normal must be flipped on back faces, and mipmaps want plain averaging of alpha: far away the grating then turns solid instead of vanishing.

## 13. Glow and temperature

`VR_Skin_Hot` (radiator skin), `VR_Bell` (torch bell) and `VR_Nozzle` (candles) have an emission map, but no emission factor. A cold ship is
dark, and the game turns the glow up. What looks right in Blender, with `T` in kelvin:

- Colour: blackbody at `max(T * 0.85, 800)`
- Strength: `2 * (T / 2000)^8`

It's styled on purpose. Real skin at these temperatures would only ever look white. 

| Hot skin | |
| --- | --- |
| At 0.5 g, burning 81.6 g/s of pellets | **1965 K** |
| Continuous limit | **2000 K** |

The four radiator spines, at azimuth 45, 135, 225 and 315, **can go dark separately**, each with the quarter of the hot skin around it. How many
coolant loops feed them, and what fails together, is not settled: that's up to the simulation, so don't read it from the pipes and
pumps in the model. The hull is one mesh, so a quarter has to be picked by azimuth in the shader.

## 14. What to draw when

| Where you are | Draw |
| --- | --- |
| Cockpit, hatch shut | `cockpit` and its props: 377 draws of 2,020 |
| Any other deck, or the hatch open | Your deck, the ones above and below, and more when looking along the ladder |
| Hot bay | `hotbay`, `torch`, `candle`, and `hull` for the inside of the skin |
| Outside | `hull`, `hotbay`, `torch`, `candle` |
| Outside, cargo door open | The above, `cargo` and `cargo_rollers` |
| Outside, spacewalk hatch open | The above and `commons` |

- **A deck's ceiling is the floor of the deck above**, so it is in that deck's file. Only the cockpit has its own.
- Wherever you draw `cargo`, draw `cargo_rollers` too.
- What the view dome shows is a camera outside the ship, so it follows the "Outside" row.

## 15. Not in there yet

- Guns and sensor array are plain placeholders, so don't build on their names or shape yet.
- The torch's throat shutter is planned, but not modelled. It closes the inside of the bell for entry, so hot gas can't reach the reactor and
  the drivers. Order: torch off, throat shut, candle doors shut.
- No markers for thruster nozzles, engine thrust, the pilot's eye outside the dome, or where a person sits.
- No ambient occlusion and no second UV map.
- No levels of detail: every triangle is as modelled.
- No ropes or cables where the game has to draw them: the cargo winch and the workshop hoist have only their hooks.
- Left out because nobody can ever see them: the tanks (section 7), some pipes and one vent. They exist in the Blender file.
- The seats still use the shared tiling textures, with several materials each. A set of their own can come later without changing files or names.

## 16. Every node, file by file

Indented under its parent. Moving parts, screens and markers are noted in brackets. Volumes and colliders are in sections 7 and 8.

### `vera_rubin_hull`

```text
Dock_Clamp_01   [hinge -Z 0 to 90°]
Dock_Clamp_02   [hinge -Z 0 to 90°]
Dock_Clamp_03   [hinge -Z 0 to 90°]
Dock_Clamp_04   [hinge -Z 0 to 90°]
Dock_Clamp_05   [hinge -Z 0 to 90°]
Dock_Clamp_06   [hinge -Z 0 to 90°]
Dock_Clamp_07   [hinge -Z 0 to 90°]
Dock_Clamp_08   [hinge -Z 0 to 90°]
Dock_Clamp_09   [hinge -Z 0 to 90°]
Dock_Clamp_10   [hinge -Z 0 to 90°]
Dock_Collar   [slide +X 0 to 0.35 m]
Door_Cargo   [slide +Y 0 to 2.42 m]
Door_EVA   [hinge -Y 0 to 110°]
Fin_1   [slide +X 0 to 3 m]
Fin_1_Door   [slide -Z 0 to 0.5 m]
Fin_1_Rails
Fin_2   [slide +X 0 to 3 m]
Fin_2_Door   [slide -Z 0 to 0.5 m]
Fin_2_Rails
Fin_3   [slide +X 0 to 3 m]
Fin_3_Door   [slide -Z 0 to 0.5 m]
Fin_3_Rails
Fin_4   [slide +X 0 to 3 m]
Fin_4_Door   [slide -Z 0 to 0.5 m]
Fin_4_Rails
Flap_1   [hinge +X -50 to 50°]
Flap_2   [hinge +X -50 to 50°]
Flap_3   [hinge +X -50 to 50°]
Flap_4   [hinge +X -50 to 50°]
Gun_A
Gun_B
Hull
Leg_1_Foot   [hinge -Z 0 to 10.69°]
Leg_1_Housing
Leg_1_Inner   [slide +Y 0 to 4.07 m]
Leg_1_Outer   [slide +Y 0 to 2.1 m]
Leg_2_Foot   [hinge -Z 0 to 10.69°]
Leg_2_Housing
Leg_2_Inner   [slide +Y 0 to 4.07 m]
Leg_2_Outer   [slide +Y 0 to 2.1 m]
Leg_3_Foot   [hinge -Z 0 to 10.69°]
Leg_3_Housing
Leg_3_Inner   [slide +Y 0 to 4.07 m]
Leg_3_Outer   [slide +Y 0 to 2.1 m]
Leg_4_Foot   [hinge -Z 0 to 10.69°]
Leg_4_Housing
Leg_4_Inner   [slide +Y 0 to 4.07 m]
Leg_4_Outer   [slide +Y 0 to 2.1 m]
Panel_Candle_A
  RCS_Tail_1
Panel_Candle_B
  RCS_Tail_2
Panel_Candle_C
  RCS_Tail_3
Panel_Candle_D
  RCS_Tail_4
RCS_Nose_1
RCS_Nose_2
RCS_Nose_3
RCS_Nose_4
Sensor_Array
Vent_Bank_1_Panel
Vent_Bank_2_Panel
Vent_Bank_3_Panel
Vent_Bank_4_Panel
```

### `vera_rubin_hotbay`

```text
Airlock_HotBay_Shield   [slide +Z 0 to 1.05 m]
Airlock_HotBay_Shield_Rails
Bulkhead_HotBay
Candle_A   [-> vera_rubin_candle]
Candle_B   [-> vera_rubin_candle]
Candle_C   [-> vera_rubin_candle]
Candle_D   [-> vera_rubin_candle]
Candle_Mount_A
Candle_Mount_B
Candle_Mount_C
Candle_Mount_D
Coolant_Torch_Return_1
Coolant_Torch_Return_2
Coolant_Torch_Return_3
Coolant_Torch_Return_4
Coolant_Torch_Supply_1
Coolant_Torch_Supply_2
Coolant_Torch_Supply_3
Coolant_Torch_Supply_4
Door_Candle_A_L_Carriage   [hinge -Y 0 to 11.2°]
  Door_Candle_A_L   [slide +Y 0 to 0.18 m]
  Door_Candle_A_L_Wheel   [hinge +Y 0 to 360°]
Door_Candle_A_R_Carriage   [hinge +Y 0 to 11.2°]
  Door_Candle_A_R   [slide +Y 0 to 0.18 m]
  Door_Candle_A_R_Wheel   [hinge +Y 0 to 360°]
Door_Candle_B_L_Carriage   [hinge -Y 0 to 11.2°]
  Door_Candle_B_L   [slide +Y 0 to 0.18 m]
  Door_Candle_B_L_Wheel   [hinge +Y 0 to 360°]
Door_Candle_B_R_Carriage   [hinge +Y 0 to 11.2°]
  Door_Candle_B_R   [slide +Y 0 to 0.18 m]
  Door_Candle_B_R_Wheel   [hinge +Y 0 to 360°]
Door_Candle_C_L_Carriage   [hinge -Y 0 to 11.2°]
  Door_Candle_C_L   [slide +Y 0 to 0.18 m]
  Door_Candle_C_L_Wheel   [hinge +Y 0 to 360°]
Door_Candle_C_R_Carriage   [hinge +Y 0 to 11.2°]
  Door_Candle_C_R   [slide +Y 0 to 0.18 m]
  Door_Candle_C_R_Wheel   [hinge +Y 0 to 360°]
Door_Candle_D_L_Carriage   [hinge -Y 0 to 11.2°]
  Door_Candle_D_L   [slide +Y 0 to 0.18 m]
  Door_Candle_D_L_Wheel   [hinge +Y 0 to 360°]
Door_Candle_D_R_Carriage   [hinge +Y 0 to 11.2°]
  Door_Candle_D_R   [slide +Y 0 to 0.18 m]
  Door_Candle_D_R_Wheel   [hinge +Y 0 to 360°]
Door_Candle_Rails_A
Door_Candle_Rails_B
Door_Candle_Rails_C
Door_Candle_Rails_D
Fin_1_Frame
Fin_2_Frame
Fin_3_Frame
Fin_4_Frame
Ladder_HotBay
Leg_1_Mount
  Leg_1_Release_Wheel   [hinge +Y 0 to 360°]
Leg_2_Mount
  Leg_2_Release_Wheel   [hinge +Y 0 to 360°]
Leg_3_Mount
  Leg_3_Release_Wheel   [hinge +Y 0 to 360°]
Leg_4_Mount
  Leg_4_Release_Wheel   [hinge +Y 0 to 360°]
Lithium_Drain_Tank
Lithium_Supply_1_HotBay
Lithium_Supply_2_HotBay
Lithium_Supply_3_HotBay
Lithium_Supply_4_HotBay
Platform_1
Platform_1_Posts
Platform_1_Rail_1
Platform_1_Rail_2
Platform_1_Rail_3
Platform_1_Rail_4
Platform_2
Platform_2_Posts
Platform_2_Rail_1
Platform_2_Rail_2
Platform_2_Rail_3
Platform_2_Rail_4
Platform_3
Platform_3_Posts
Platform_3_Rail_1
Platform_3_Rail_2
Platform_3_Rail_3
Platform_3_Rail_4
Seal_Torch
Shield_Plug
Shield_Trim
Thrust_Frame
Torch   [-> vera_rubin_torch]
Vent_Bank_1_HotBay
Vent_Bank_2_HotBay
```

### `vera_rubin_engineering`

```text
Airlock_HotBay
  Airlock_HotBay_Door   [hinge +Y 0 to 105°]
    Airlock_HotBay_Door_Wheel_In   [hinge +Y 0 to 360°]
    Airlock_HotBay_Door_Wheel_Out   [hinge +Y 0 to 360°]
  Airlock_HotBay_Hatch   [hinge +X 0 to 95°]
    Airlock_HotBay_Hatch_Wheel_Top   [hinge +Y 0 to 360°]
    Airlock_HotBay_Hatch_Wheel_Under   [hinge +Y 0 to 360°]
  Airlock_HotBay_Valve_Wheel   [hinge +Y 0 to 360°]
  Lamp_Airlock_HotBay_Go
  Lamp_Airlock_HotBay_Stop
Bank_1   [-> vera_rubin_power_ring]
Bank_2   [-> vera_rubin_power_ring]
Breakers_Engineering_A
Breakers_Engineering_B
Console_Engineering
Controls_Airlock_HotBay_In   [screen airlock_hotbay_in_controls]
Controls_Airlock_HotBay_Out   [screen airlock_hotbay_out_controls]
Controls_Breakers_A   [screen breakers_a_controls]
Controls_Breakers_B   [screen breakers_b_controls]
Controls_Engineering_Coolant   [screen engineering_coolant_controls]
Controls_Engineering_Fuel   [screen engineering_fuel_controls]
Controls_Engineering_Hotbay   [screen engineering_hotbay_controls]
Controls_Engineering_Power   [screen engineering_power_controls]
Controls_Engineering_Torch   [screen engineering_torch_controls]
Deck_Engineering
Ladder_Main_Engineering
Lamp_Console_Engineering_Alarm
Lights_Engineering
Lithium_Shaft_Engineering
Lithium_Supply_1_Engineering
Lithium_Supply_2_Engineering
Lithium_Supply_3_Engineering
Lithium_Supply_4_Engineering
Locker_Suits_HotBay
  Locker_Suits_HotBay_Door_1   [hinge -Y 0 to 110°]
  Locker_Suits_HotBay_Door_2   [hinge -Y 0 to 110°]
Pump_Coolant_1
  Pump_Coolant_1_Panel   [hinge +Y 0 to 100°]
  Pump_Coolant_1_Unit
Pump_Coolant_2
  Pump_Coolant_2_Panel   [hinge +Y 0 to 100°]
  Pump_Coolant_2_Unit
Pump_Coolant_3
  Pump_Coolant_3_Panel   [hinge +Y 0 to 100°]
  Pump_Coolant_3_Unit
Pump_Coolant_4
  Pump_Coolant_4_Panel   [hinge +Y 0 to 100°]
  Pump_Coolant_4_Unit
Screen_Airlock_HotBay_In   [screen airlock_hotbay_in]
Screen_Airlock_HotBay_Out   [screen airlock_hotbay_out]
Screen_Engineering_Coolant   [screen engineering_coolant]
Screen_Engineering_Fuel   [screen engineering_fuel]
Screen_Engineering_Hotbay   [screen engineering_hotbay]
Screen_Engineering_Power   [screen engineering_power]
Screen_Engineering_Torch   [screen engineering_torch]
Skirt_Engineering_Breakers_A
Skirt_Engineering_Breakers_B
Skirt_Engineering_Console
Skirt_Engineering_Workbench
Tool_Driver_6
Tool_Driver_7
Tool_Driver_8
Tool_Wrench_1
Tool_Wrench_2
Tool_Wrench_3
Tool_Wrench_4
Tool_Wrench_5
Vent_Bank_1_Engineering
Vent_Bank_2_Engineering
Workbench_Engineering
```

### `vera_rubin_cargo`

```text
Ceiling_Cargo
Controls_Airlock_Cargo_In   [screen airlock_cargo_in_controls]
Controls_Airlock_Cargo_Out   [screen airlock_cargo_out_controls]
Controls_Cargo   [screen cargo_controls]
Deck_Cargo
Desk_Cargo
  Desk_Cargo_Door_1   [hinge +Y 0 to 100°]
  Desk_Cargo_Door_2   [hinge +Y 0 to 100°]
Floor_Panel_Cargo
Ladder_Main_Cargo
Lights_Cargo
Lining_Cargo
Lithium_Shaft_Cargo
Passage_Cargo
  Airlock_Cargo
  Airlock_Cargo_Fittings
  Door_Cargo_Inner_L   [hinge +Y 0 to 23.4°]
    Door_Cargo_Inner_L_Wheel   [hinge +Y 0 to 360°]
  Door_Cargo_Inner_R   [hinge -Y 0 to 23.4°]
    Door_Cargo_Inner_R_Wheel   [hinge +Y 0 to 360°]
Rack_Cargo_A
  Net_Cargo_1
  Net_Cargo_2
  Net_Cargo_3
Rack_Cargo_B
  Net_Cargo_4
  Net_Cargo_5
  Net_Cargo_6
Rail_Ladder_Cargo
Screen_Airlock_Cargo_In   [screen airlock_cargo_in]
Screen_Airlock_Cargo_Out   [screen airlock_cargo_out]
Screen_Cargo   [screen cargo]
Straps_Cargo
Vent_Bank_3
Winch_Cargo
  Winch_Cargo_Hook   [slide +X 0 to 9.6 m]
```

### `vera_rubin_quarters`

```text
Bank_3   [-> vera_rubin_power_ring]
Cabin_1
  Cabin_1_Bed
  Cabin_1_Blanket
  Cabin_1_Desk   [hinge -X 0 to 90°]
  Cabin_1_Door   [hinge +Y 0 to 88°]
  Cabin_1_Harness
  Cabin_1_Locker_Low   [hinge -Y 0 to 95°]
  Cabin_1_Locker_Tall   [hinge -Y 0 to 95°]
  Cabin_1_Pips
  Cabin_1_Step   [hinge -X 0 to 90°]
  Lights_Cabin_1
Cabin_2
  Cabin_2_Bed
  Cabin_2_Blanket
  Cabin_2_Desk   [hinge -X 0 to 90°]
  Cabin_2_Door   [hinge +Y 0 to 88°]
  Cabin_2_Harness
  Cabin_2_Locker_Low   [hinge -Y 0 to 95°]
  Cabin_2_Locker_Tall   [hinge -Y 0 to 95°]
  Cabin_2_Pips
  Cabin_2_Step   [hinge -X 0 to 90°]
  Lights_Cabin_2
Cabin_3
  Cabin_3_Bed
  Cabin_3_Blanket
  Cabin_3_Desk   [hinge -X 0 to 90°]
  Cabin_3_Door   [hinge +Y 0 to 88°]
  Cabin_3_Harness
  Cabin_3_Locker_Low   [hinge -Y 0 to 95°]
  Cabin_3_Locker_Tall   [hinge -Y 0 to 95°]
  Cabin_3_Pips
  Cabin_3_Step   [hinge -X 0 to 90°]
  Lights_Cabin_3
Cabin_4
  Cabin_4_Bed
  Cabin_4_Blanket
  Cabin_4_Desk   [hinge -X 0 to 90°]
  Cabin_4_Door   [hinge +Y 0 to 88°]
  Cabin_4_Harness
  Cabin_4_Locker_Low   [hinge -Y 0 to 95°]
  Cabin_4_Locker_Tall   [hinge -Y 0 to 95°]
  Cabin_4_Pips
  Cabin_4_Step   [hinge -X 0 to 90°]
  Lights_Cabin_4
Ceiling_Quarters
Controls_Cabin_1   [screen cabin_1_controls]
Controls_Cabin_2   [screen cabin_2_controls]
Controls_Cabin_3   [screen cabin_3_controls]
Controls_Cabin_4   [screen cabin_4_controls]
Deck_Quarters
Floor_Panel_Quarters
Ladder_Main_Quarters
Lights_Quarters
Lining_Quarters
Lithium_Shaft_Quarters
Monitor_Quarters
Partition_Quarters_1
Partition_Quarters_2
Partition_Quarters_3
Partition_Quarters_4
Partition_Quarters_5
Partition_Quarters_6
Rail_Ladder_Quarters
Screen_Cabin_1   [screen cabin_1]
Screen_Cabin_2   [screen cabin_2]
Screen_Cabin_3   [screen cabin_3]
Screen_Cabin_4   [screen cabin_4]
Screen_Quarters_Storm   [screen quarters_storm]
Storm_Stores_A
  Storm_Stores_A_Door_1   [hinge +Y 0 to 100°]
  Storm_Stores_A_Door_2   [hinge +Y 0 to 100°]
  Storm_Stores_A_Door_3   [hinge +Y 0 to 100°]
  Storm_Stores_A_Door_4   [hinge +Y 0 to 100°]
  Storm_Stores_A_Door_5   [hinge +Y 0 to 100°]
Storm_Stores_B
  Storm_Stores_B_Door_1   [hinge +Y 0 to 100°]
  Storm_Stores_B_Door_2   [hinge +Y 0 to 100°]
  Storm_Stores_B_Door_3   [hinge +Y 0 to 100°]
  Storm_Stores_B_Door_4   [hinge +Y 0 to 100°]
  Storm_Stores_B_Door_5   [hinge +Y 0 to 100°]
Washroom_Quarters
  Washroom_Quarters_Door   [hinge +Y 0 to 88°]
  Washroom_Quarters_Store
    Washroom_Quarters_Store_Door_1   [hinge +Y 0 to 80°]
    Washroom_Quarters_Store_Door_2   [hinge +Y 0 to 80°]
Water_Pipes_Quarters_Quarters
```

### `vera_rubin_commons`

```text
Airlock_EVA
  Airlock_EVA_Door   [hinge +Y 0 to 95°]
    Airlock_EVA_Door_Wheel_In   [hinge +Y 0 to 360°]
    Airlock_EVA_Door_Wheel_Out   [hinge +Y 0 to 360°]
Bench_Commons
  Bench_Commons_Cushions
Ceiling_Commons
Cladding_Shaft_Commons
Controls_Airlock_EVA_In   [screen airlock_eva_in_controls]
Controls_Airlock_EVA_Out   [screen airlock_eva_out_controls]
Deck_Commons
Floor_Panel_Commons
Galley_Commons
  Galley_Commons_Base_Door_1   [hinge +Y 0 to 100°]
  Galley_Commons_Base_Door_2   [hinge +Y 0 to 100°]
  Galley_Commons_Base_Door_3   [hinge +Y 0 to 100°]
  Galley_Commons_Base_Door_4   [hinge +Y 0 to 100°]
  Galley_Commons_Base_Door_5   [hinge +Y 0 to 100°]
  Galley_Commons_Base_Door_6   [hinge +Y 0 to 100°]
  Galley_Commons_Cold_Door_1   [hinge +Y 0 to 100°]
  Galley_Commons_Dry_Door_1   [hinge +Y 0 to 100°]
  Galley_Commons_Oven   [hinge +Z 0 to 85°]
  Galley_Commons_Wall_Door_1   [hinge +Y 0 to 100°]
  Galley_Commons_Wall_Door_2   [hinge +Y 0 to 100°]
  Galley_Commons_Wall_Door_3   [hinge +Y 0 to 100°]
  Galley_Commons_Wall_Door_4   [hinge +Y 0 to 100°]
  Galley_Commons_Wall_Door_5   [hinge +Y 0 to 100°]
  Galley_Commons_Wall_Door_6   [hinge +Y 0 to 100°]
Handholds_Commons
Ladder_Main_Commons
Lights_Airlock_EVA
Lights_Commons
Lining_Commons
Lithium_Shaft_Commons
Lithium_Trunk
Locker_Suits_EVA
  Locker_Suits_EVA_Door_1   [hinge +Y 0 to 100°]
  Locker_Suits_EVA_Door_2   [hinge +Y 0 to 100°]
Medical_Commons
  Medical_Commons_Door   [hinge +Y 0 to 100°]
Rail_Ladder_Commons
Rug_Commons
Screen_Airlock_EVA_In   [screen airlock_eva_in]
Screen_Airlock_EVA_Out   [screen airlock_eva_out]
Screen_Commons_Wall   [screen commons_wall]
Shelf_Commons
  Books_Commons
Sideboard_Commons
  Sideboard_Commons_Door_1   [hinge +Y 0 to 100°]
  Sideboard_Commons_Door_2   [hinge +Y 0 to 100°]
  Sideboard_Commons_Door_3   [hinge +Y 0 to 100°]
  Sideboard_Commons_Door_4   [hinge +Y 0 to 100°]
Soffit_Commons
Table_Commons
Trainer_Commons
  Trainer_Commons_Bench   [hinge +Z 0 to 90°]
    Trainer_Commons_Bench_Leg   [hinge -Z 0 to 90°]
Water_Pipes_Quarters_Commons
```

### `vera_rubin_workshop`

```text
Bank_4   [-> vera_rubin_power_ring]
Ceiling_Workshop
Controls_Mill_Workshop   [screen mill_workshop_controls]
Controls_Printer_Workshop   [screen printer_workshop_controls]
Controls_Workshop   [screen workshop_controls]
Deck_Workshop
Floor_Panel_Workshop
Hoist_Workshop
  Hoist_Workshop_Trolley   [slide -X 0 to 4 m]
    Hoist_Workshop_Trolley_Hook   [slide -Y 0 to 13.36 m]
Ladder_Main_Workshop
Lights_Workshop
Lining_Workshop
Rail_Ladder_Workshop
Screen_Workshop   [screen workshop]
Spare_Pump_Pallet
  Spare_Pump_Unit
Spares_Workshop
  Spare_Optics_1
  Spare_Optics_2
  Spare_Optics_3
  Spare_Torch_Laser
Stand_Workshop
  Stand_Workshop_Turntable   [hinge +Y 0 to 360°]
    Stand_Workshop_Turntable_Cradle   [hinge -Z 0 to 360°]
Stores_Workshop_A
  Stores_Workshop_A_Door_1   [hinge +Y 0 to 100°]
  Stores_Workshop_A_Door_2   [hinge +Y 0 to 100°]
  Stores_Workshop_A_Door_3   [hinge +Y 0 to 100°]
  Stores_Workshop_A_Door_4   [hinge +Y 0 to 100°]
Stores_Workshop_B
  Stores_Workshop_B_Door_1   [hinge +Y 0 to 100°]
  Stores_Workshop_B_Door_2   [hinge +Y 0 to 100°]
  Stores_Workshop_B_Door_3   [hinge +Y 0 to 100°]
  Stores_Workshop_B_Door_4   [hinge +Y 0 to 100°]
  Stores_Workshop_B_Door_5   [hinge +Y 0 to 100°]
Tool_Clamp_Workshop_1
Tool_Clamp_Workshop_2
Tool_Clamp_Workshop_3
Tool_Clamp_Workshop_4
Tool_Driver_Workshop_1
Tool_Driver_Workshop_2
Tool_Driver_Workshop_3
Tool_Driver_Workshop_4
Tool_Driver_Workshop_5
Tool_Driver_Workshop_6
Tool_Driver_Workshop_7
Tool_Driver_Workshop_8
Tool_Hammer_Workshop_1
Tool_Hammer_Workshop_2
Tool_Hammer_Workshop_3
Tool_Hammer_Workshop_4
Tool_Wrench_Workshop_1
Tool_Wrench_Workshop_2
Tool_Wrench_Workshop_3
Tool_Wrench_Workshop_4
Tool_Wrench_Workshop_5
Tool_Wrench_Workshop_6
Tool_Wrench_Workshop_7
Tool_Wrench_Workshop_8
Tool_Wrench_Workshop_9
Workbench_Workshop
  Electronics_Workshop
  Gas_Workshop
  Glovebox_Workshop
  Mill_Workshop
    Mill_Workshop_Door   [hinge +Y 0 to 100°]
  Printer_Workshop
    Printer_Workshop_Door   [hinge +Y 0 to 100°]
  Tools_Workshop
```

### `vera_rubin_cockpit`

```text
Avionics_A
Avionics_A_1_Box_1 to Avionics_A_1_Box_5   [-> vera_rubin_electronics_a]
Avionics_A_2_Box_1 to Avionics_A_2_Box_5   [-> vera_rubin_electronics_a]
Avionics_A_3_Box_1 to Avionics_A_3_Box_5   [-> vera_rubin_electronics_a]
Avionics_A_4_Box_1 to Avionics_A_4_Box_5   [-> vera_rubin_electronics_a]
Avionics_A_5_Box_1 to Avionics_A_5_Box_5   [-> vera_rubin_electronics_a]
Avionics_B
Avionics_B_1_Box_1 to Avionics_B_1_Box_5   [-> vera_rubin_electronics_b]
Avionics_B_2_Box_1 to Avionics_B_2_Box_5   [-> vera_rubin_electronics_b]
Avionics_B_3_Box_1 to Avionics_B_3_Box_5   [-> vera_rubin_electronics_b]
Avionics_B_4_Box_1 to Avionics_B_4_Box_5   [-> vera_rubin_electronics_b]
Avionics_B_5_Box_1 to Avionics_B_5_Box_5   [-> vera_rubin_electronics_b]
Ceiling_Cockpit
Chart_Table_Cockpit
  Screen_Cockpit_Chart   [screen cockpit_chart]
Console_Cockpit
  Console_Cockpit_Door_1   [hinge +Y 0 to 100°]
  Console_Cockpit_Door_2   [hinge +Y 0 to 100°]
  Console_Cockpit_Door_3   [hinge +Y 0 to 100°]
  Console_Cockpit_Door_4   [hinge +Y 0 to 100°]
  Console_Cockpit_Door_5   [hinge +Y 0 to 100°]
  Console_Cockpit_Door_6   [hinge +Y 0 to 100°]
Controls_Cockpit_Hatch   [screen cockpit_hatch]
Deck_Cockpit
Extinguishers_Cockpit
Handholds_Cockpit
Hatch_Cockpit_Seat
  Hatch_Cockpit   [hinge -X 0 to 100°]
    Hatch_Cockpit_Bolts_L   [slide -X 0 to 0.05 m]
    Hatch_Cockpit_Bolts_R   [slide -X 0 to 0.05 m]
    Hatch_Cockpit_Wheel   [hinge +Y 0 to 270°]
Ladder_Main_Cockpit
Lights_Cockpit
Lining_Cockpit
Panel_Hatch_Cockpit
Rail_Ladder_Cockpit
Screen_Cockpit_Status   [screen cockpit_status]
Seat_Copilot   [-> vera_rubin_seat_pilot]
Seat_Pilot   [-> vera_rubin_seat_pilot]
Seat_Rear_L   [-> vera_rubin_seat_rear]
Seat_Rear_R   [-> vera_rubin_seat_rear]
Stores_Cockpit
  Stores_Cockpit_High_Door_1   [hinge +Y 0 to 100°]
  Stores_Cockpit_High_Door_2   [hinge +Y 0 to 100°]
  Stores_Cockpit_High_Door_3   [hinge +Y 0 to 100°]
  Stores_Cockpit_Low_Door_1   [hinge +Y 0 to 100°]
  Stores_Cockpit_Low_Door_2   [hinge +Y 0 to 100°]
  Stores_Cockpit_Low_Door_3   [hinge +Y 0 to 100°]
Stores_Cockpit_O2
  Oxygen_Cockpit
  Stores_Cockpit_O2_Door_1   [hinge +Y 0 to 100°]
  Stores_Cockpit_O2_Door_2   [hinge +Y 0 to 100°]
  Stores_Cockpit_O2_Door_3   [hinge +Y 0 to 100°]
```

### `vera_rubin_cargo_rollers`

```text
Rollers_Cargo
```

### `vera_rubin_torch`

```text
Torch
  Torch_Bell
  Torch_Coil_1
  Torch_Coil_2
  Torch_Coil_3
  Torch_Coil_4
  Torch_Laser_01
  Torch_Laser_02
  Torch_Laser_03
  Torch_Laser_04
  Torch_Laser_05
  Torch_Laser_06
  Torch_Laser_07
  Torch_Laser_08
  Torch_Laser_09
  Torch_Laser_10
  Torch_Laser_11
  Torch_Laser_12
  Torch_Optic_01
  Torch_Optic_02
  Torch_Optic_03
  Torch_Optic_04
  Torch_Optic_05
  Torch_Optic_06
  Torch_Optic_07
  Torch_Optic_08
  Torch_Optic_09
  Torch_Optic_10
  Torch_Optic_11
  Torch_Optic_12
```

### `vera_rubin_candle`

```text
Candle
  Candle_Gimbal
    Candle_Gimbal_Ring   [hinge +Z -5 to 5°]
      Nozzle   [hinge +X -5 to 5°]
  Candle_Magnets
```

### `vera_rubin_power_ring`

```text
Power_Ring
  Power_Ring_Segment_1
  Power_Ring_Segment_2
  Power_Ring_Segment_3
  Power_Ring_Segment_4
  Power_Ring_Segment_5
  Power_Ring_Segment_6
  Power_Ring_Segment_7
  Power_Ring_Segment_8
```

### `vera_rubin_seat_pilot`

```text
Seat
  Seat_Dampers
  Seat_Frame   [slide -Y 0 to 0.13 m]
    Seat_Cradle   [hinge -Z -30 to 30°]
      Seat_Couch   [hinge +X -64 to 5°]
        Seat_Arm_L   [hinge -X 0 to 80°]
          Controls_Seat_L   [screen seat_l_controls]
          Controls_Seat_Side_L   [screen seat_l_side_controls]
          Seat_Throttle   [slide -Z 0 to 0.1 m]
        Seat_Arm_R   [hinge -X 0 to 80°]
          Controls_Seat_R   [screen seat_r_controls]
          Controls_Seat_Side_R   [screen seat_r_side_controls]
          Seat_Stick_Gimbal   [hinge -Z -14 to 14°]
            Seat_Stick   [hinge +X -14 to 14°]
        Seat_Footrest   [slide -Z -0.04 to 0.1 m]
        Seat_Headrest   [slide -Z -0.03 to 0.1 m]
        Seat_Screens   [hinge +Y 0 to 125°]
          Screen_Seat_Centre   [screen seat_centre]
          Screen_Seat_Left   [screen seat_left]
          Screen_Seat_Right   [screen seat_right]
      Seat_Cradle_Wheel   [hinge +Y 0 to 360°]
    Seat_Frame_Wheel   [hinge +Y 0 to 360°]
Seat_Dome_Rails
  Seat_Dome   [hinge +X -64 to 0°]
    Screen_Seat_Dome   [screen seat_dome]
Seat_Leads
```

### `vera_rubin_seat_rear`

```text
Seat
  Seat_Dampers
  Seat_Frame   [slide -Y 0 to 0.13 m]
    Seat_Cradle   [hinge -Z -30 to 30°]
      Seat_Couch   [hinge +X -64 to 5°]
        Seat_Arm_L   [hinge -X 0 to 80°]
          Controls_Seat_L   [screen seat_l_controls]
          Controls_Seat_Side_L   [screen seat_l_side_controls]
        Seat_Arm_R   [hinge -X 0 to 80°]
          Controls_Seat_R   [screen seat_r_controls]
          Controls_Seat_Side_R   [screen seat_r_side_controls]
        Seat_Footrest   [slide -Z -0.04 to 0.1 m]
        Seat_Headrest   [slide -Z -0.03 to 0.1 m]
        Seat_Screens   [hinge +Y 0 to 125°]
          Screen_Seat_Centre   [screen seat_centre]
      Seat_Cradle_Wheel   [hinge +Y 0 to 360°]
    Seat_Frame_Wheel   [hinge +Y 0 to 360°]
Seat_Leads
```

### `vera_rubin_electronics_a`

```text
Electronics_A
```

### `vera_rubin_electronics_b`

```text
Electronics_B
```
