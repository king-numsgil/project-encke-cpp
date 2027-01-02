# Vera Rubin, engine export

Written by `VeraRubin/export_engine.py`. Everything except this file is overwritten by the next export: don't edit it here.
**`VERA_RUBIN.md` is the full manual:** every name, joint, screen, material, tank and volume.

## Files

16 glTF files, each with its own `.bin`, sharing the 28 images in `textures/`. All names start with `vera_rubin_`.

- **Ship files**, all in ship space, so they fit together at the same origin: `hull`, `hotbay`, `engineering`, `cargo`,
  `quarters`, `commons`, `workshop`, `cockpit`, `cargo_rollers`.
- **`cargo_rollers` is for show only: collision off.** Draw it wherever you draw `cargo`. The rollers stand 23 mm proud of a flat
  floor, and walking over them jerks the camera. The tie-down grid is now part of the floor itself, level with it, and does collide.
- **Props**, each around its own origin: `torch`, `candle`, `power_ring`, `seat_pilot`, `seat_rear`, `electronics_a`,
  `electronics_b`.

Metres, bow toward +Y, tail at 0, feet on the ground at y = -2.5.

## Placing the props

Without this step the ship has no engines, seats or power rings. An empty node in a ship file with an `asset` extra says where
a prop goes: `asset` is the file name without `.gltf`, the node's transform is the prop's, the node's name is that instance's id.

    { "name": "Candle_B", "translation": [...], "rotation": [...], "extras": { "asset": "vera_rubin_candle" } }

63 of them: 1 torch, 4 candles, 4 power rings, 2 + 2 seats, 50 electronics boxes. Node names and `screen` names inside a prop
are the same in every instance (`Seat_Couch`, `seat_dome`), so an id needs the marker's name as well.

## Volumes and colliders

All `physics: "convex_hull"`, never more than 255 points, and without a material.

- `VOL_*`, 16: six decks, five ladder openings between them and one to the hot bay, three airlocks, and the hot bay itself.
  Neighbours overlap, so somebody climbing or passing a door is always in at least one. `VOL_HotBay` has an extra
  `airless: true`: inside the ship, but no air. Each volume is in the file of its deck.
- `COL_*`, 86, all in `hull`: 66 plates of the outer hull, open at the cargo door, the EVA hatch and the torch bell, plus 20 for
  legs, fins and nose flaps. Those 20 are children of the part they belong to, so their transform includes the parent's.
- The doors themselves have no collider.

## What to draw

- With the cockpit hatch shut, the cockpit and its props are enough: 377 draws of 2,022.
- The other decks are open to each other through the ladder holes: draw your own, the ones above and below, and further ones
  when looking along the ladder. A deck's ceiling is the floor of the deck above, so it is in that deck's file.
- From the hot bay, the inside of the skin shows: draw `hull` too. From outside, draw `hull`, `hotbay`, `torch` and `candle`;
  with the cargo door open also `cargo` and `cargo_rollers`, with the EVA hatch open also `commons`.

## Good to know

- `VR_Grating` is the only material that is `MASK` and `doubleSided`.
- `VR_Skin_Hot`, `VR_Bell` and `VR_Nozzle` have an emission map but no emission factor: a cold ship is dark. The game sets colour
  and strength from temperature.
- Normal maps are stored at half slope, because the engine doubles them.
- `joint` axes are in glTF axes, local to the node.
- She is exported standing on the pad: legs, tail fins with their slot doors, and the tail doors are already at their joint's
  maximum. Everything else is at 0.
- The view dome (`Screen_Seat_Dome`) and the chart table (`Screen_Cockpit_Chart`) are not flat rectangles.
  The dome is a piece of a sphere around `eye`; `fov_deg` and `el_deg` say which piece, and it stays black without them.
- Guns and sensor array are plain placeholders.
