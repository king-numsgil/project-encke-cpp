# Changing the game's data, and adding ships

Ships and scenes are JSON, in the game's mod, `mods/base`. A mod can add files of
the same kinds, and it can change the game's without touching them, by **patches**.
This guide builds `tug`, which does both, without any code:

- the torch of the player's ship, the Vera Rubin, pulls 1.5 g instead of 1;
- a second ship, with engines of its own, floats beside it.

All of it is in [`examples/tug/`](examples/tug/). To try it, copy that folder to
`mods/` and build. Read [mod.json](mod-json.md) before this.

```json
{
    "id": "tug",
    "name": "A tug, and a stronger drive",
    "version": "1.0.0",
    "encke": "0.1.0",
    "dependencies": {
        "base": "0.1.0"
    }
}
```

There is no `assembly`, since there is no code. `base` is there because a mod can
only patch the files of mods it depends on.

## A patch

Every `.json` file in a mod's `patches` folder is one. This is
`patches/stronger_drive.json`:

```json
{
    "target": "base:modules/vera_rubin_torch.json",
    "changes": [
        { "op": "replace", "path": "/torch/auto_g", "value": 1.5 }
    ]
}
```

`target` is the file to change: a mod's id, a colon, and the file's place in that
mod's folder. `changes` are made one after another:

| `op` | What it does |
| --- | --- |
| `replace` | Gives something that is there another `value`. |
| `add` | Adds a key with a `value`, or, to a list, puts it before the item at that place; `-` is the end of the list. |
| `remove` | Takes something away. It has no `value`. |

`path` says where, one key after another from the top of the file, each after a `/`.
Items of a list go by number, from 0. A `/` in a key is written `~1`, and a `~` is
`~0`.

The game's files give everything a name where they can, so that a path does not
depend on what other mods have added before it.

These are the operations of [JSON Patch](https://datatracker.ietf.org/doc/html/rfc6902)
with the same names.

### Several mods

Patches are made in the order mods load, and within a mod by file name. If two change
the same thing, the later one stands, and the log says so. Every change is in the
log.

A patch that does not fit stops the game before it starts, and says which file and
which change. That is meant to happen when the game changes under a mod: a patch
that quietly did nothing would be harder to find.

## A ship

A hull comes with its decks laid out. Its owner does not rebuild it, but equips it.
So a ship takes three kinds of file:

| Folder | What it has |
| --- | --- |
| `ships/` | A kind of ship: the hull and its decks, its mass, where its pilot sits, its displays, and the **slots** it has for modules. |
| `modules/` | A **module**, which goes in a slot: its mass, its models if it is to be seen, its engines if it has any, and the switches, gauges, glows and pages that go with it. |
| `loadouts/` | A ship as it is equipped: its kind, and a module for each slot. |

The keys are explained in the game's own files:
[`ships/torchship.json`](../../mods/base/ships/torchship.json),
[`modules/torchship_engines.json`](../../mods/base/modules/torchship_engines.json) and
[`loadouts/torchship.json`](../../mods/base/loadouts/torchship.json).

They name each other by id: `tug:tug_engines` among modules is the file
`modules/tug_engines.json` in the mod `tug`. The tug is the game's older torchship with
other engines, so it needs only two files: those engines, and a loadout with them in.

```json
{
    "ship": "base:torchship",
    "modules": {
        "engines": "tug:tug_engines"
    }
}
```

A module fits a slot when both say the same thing in `fits`. The torchship has one
slot so far. What a slot takes is up to the hull: a mod can make one with a
**mission deck**, a slot for modules that each bring the models of a whole deck.

A module brings everything that comes and goes with it, in the same words as a ship's file:
`knobs`, `gauges`, `glows`, `moves` and `pages`, and `plumes` besides. The slot's `panel` names the ship's panel that its
switches go on, and that gets a tab for each of its pages.
[`modules/vera_rubin_candles.json`](../../mods/base/modules/vera_rubin_candles.json) has some
of each. [Switches, gauges, and pages to touch](switches.md) is about what they are, and about
`ports`, by which a module has power, cooling and propellant of the ship.
[Equipment that runs on the ship](modules.md) builds one, with a slot for it.

A mod's own ship can borrow another's models. `base:` before a file takes it from
the game's mod; without it, the file is the mod's own.

```json
"hull": { "file": "base:models/torchship/torchship.gltf", "indoors": false, "collider": "none" }
```

## Putting it in the world

What is in space as a game begins is in the game's
[`scenes/space.json`](../../mods/base/scenes/space.json). A ship is added to it like
anything else, by a patch:

```json
{
    "target": "base:scenes/space.json",
    "changes": [
        {
            "op": "add",
            "path": "/ships/tug",
            "value": {
                "loadout": "tug:tug",
                "player": 0,
                "flown": true,
                "over": {
                    "body": "earth",
                    "latitude": 62.03262,
                    "longitude": -34.37746770784939,
                    "altitude": 400000,
                    "heading": 90,
                    "pitch": -20
                }
            }
        }
    ]
}
```

`player` is whose it is; nobody's ship is flown by nobody, so it drifts. To begin in
the tug instead, patch the player's own ship:

```json
{ "op": "replace", "path": "/ships/player/loadout", "value": "tug:tug" }
```

A planet or a moon is added the same way: see
[Planets, moons and the way between them](bodies.md).

## Models of your own

A ship's models are glTF files, one unit a metre, with +Y toward the bow. Put them in
the mod's `models` folder. What they need besides something to look at is in
[`ENGINE.md`](../../mods/base/models/torchship/ENGINE.md), written for the torchship:
the shapes the hull collides with, and the volumes that say where aboard is. A ship
without hull shapes stays where it is put and cannot fly.

A model whose file is broken does not load, and the log says which number in it is
wrong. One thing a correct file can do is refused too: sparse accessors, which some
exporters write for morph targets or to make a file smaller. The log then has
`is a sparse accessor, which is not supported`, and the model's place stays empty.
Export it again without them; in Blender's glTF exporter that is the option to
write sparse accessors, left off.

## From code

A mod with code can read any of these files, patched, with `ReadJson` and find a
model with `FindFile`, and add ships, planets and stars itself, through
`SimContext.World`. The game's [`SceneBuilder.cs`](../../mods/base/World/SceneBuilder.cs)
does all of that. A ship your code adds is yours to fly: the game flies only those in
its scenes.

## What cannot be done yet

- Ships are there from the start of a game. None can come or go during it.
- A second ship's displays stay dark.
- Modules cannot be changed during a game.
