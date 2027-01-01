# Saves

A player has **universes**, each with one state. Where a universe stands is saved over what
it was, on leaving it, every five minutes, and from the menu. The three saves before the
last are kept.

| Where | Has |
| --- | --- |
| `src/app_saves.cpp` | when to save, what the menu asks, putting one game in place of another |
| `src/ui/universe_menu` | the menu, in ImGui until the game has its own UI |
| `managed/ModHost/SaveFiles.cs` | the files: names, older saves, which can be loaded |
| `managed/ModHost/SimSession.cs` | gathers a save, and starts a game from one |
| `managed/Encke.Api/SaveDocument.cs` | what is in a file, and the steps from older formats |
| `managed/Encke.Api/SaveFitter.cs` | how a mod's saved state is made to fit its types of today |
| `managed/Encke.Api/Saves.cs` | what mods see: `SaveWriter`, `SavedGame`, `SavedShip` |

`docs/modding/saves.md` is the guide for mods.

## What is in a save

- For every ship, whichever mod's, the API writes where she is, how she moves, whose she is,
  her knobs, her gauges, the page on each display and how far its lists are scrolled. The gauges are there because systems read each
  other's between two ticks, and a mod's module may keep its state in them.
- Each mod's simulation half writes the rest in `OnSave`, under its own id. The game's
  systems each have a `State` record, with `Save` and `Restore`.
- A ship's **definition is not in it**. The game's mod writes the name of her loadout and of
  the module in each slot, and builds her from today's files. So a ship gets whatever is fixed or
  tuned in them. Full copies were the first plan, and would have kept every old mistake.
- Stars and bodies are not in it either. They come from the scene's file. So a ship is saved with
  the body she is nearest to and where that was, and moves along if it is elsewhere when she is
  loaded. If it is not, her position is used as it is, to the last bit.
- Which of the scene file's ships the universe has had. One that is added to the file later
  comes to older universes too, and one that was lost stays lost.
- The highest number a ship ever had. None is given twice, so what refers to a lost ship never
  means another.
- The steps so far are, so that systems tick on the same steps as they would have.
- The mods there were, with their versions.

Commands still waiting for a step are not saved, nor is who sits where.

## Loading

Loading is a new game in the same process, as between two scenarios: `Game::restart`
rebuilds the physics and calls `Game::start`. `read_save` reads the file first and holds it for the
next `sim_start`, so a file that cannot be loaded leaves the game that runs alone.

- **A missing mod refuses the save**, and the menu names it. A mod in another version is only
  noted.
- **What no longer fits is dropped with a line in the log**: a knob, a position, a gauge, a
  page, a key of a state, a module. What the save lacks starts as in a new game.
- **The torch is loaded out**, and waits for the lever to come to zero. The lever is a key or a
  stick, which can stand anywhere by then. Candles that were lit stay lit, and idle with the
  lever at zero.
- The player is put in the pilot's seat, even one who was floating outside when it was saved.

### When the game changes

- **A mod's own state**, the game's included, needs no new format. `SaveFitter` goes through what
  was saved value by value, along the type it is read into. A value that does not read costs that
  value, never the list it is in. What is new in an item of a list takes the default in the
  type. An array that must keep its length is marked `[FixedCount]`.
- **Format 2** came with gravity. The step to it (`SaveUpgrades.IntoOrbit`) gives every ship near
  the Earth or the Moon the velocity of a circular orbit, going east, besides what she had. A step has
  the figures of its time written in, and does not ask the game of today for them.
- **Format 3** came with the Moon's pull. A ship's place is from the body she is about, whose name
  is beside it, and the save has the clock that the bodies' orbits go by. The step to it
  (`SaveUpgrades.AboutABody`) goes by where the Earth and the Moon stood still, and starts the clock
  at 0, which has them in those same places.
- **Format 4** came with lists that scroll (`SaveUpgrades.WithLists`): each ship has `scrolls`, by
  display, page and list. A place on a page that no mod has any more is kept, in case the mod
  comes back.
- **`SaveDocument` and what is in it** are the API's, and `SaveJson.Format` is their number. Raise
  it with any change there, a new section included, and add a step to `SaveJson.Upgrades` that
  makes the last format into the new one. A file goes through every step since its own. An older
  Encke refuses a newer format, where it would otherwise drop what it does not know.

## The files

`%APPDATA%\encke\saves\<folder>\universe.json`, with `universe.1.json` to `universe.3.json`
for the older ones, 3 the oldest. The folder is made from the name, without what Windows
does not allow; the name itself is in the file.

A save is written whole under another name, flushed, and then swapped in. Only after that do
the older ones move along: saves that fail over and over would otherwise push them all out.

## When it saves

- If saving fails as the player leaves a universe or quits, the menu says so and the game goes
  on. Asked again, it leaves without saving.
- After a mod's exception nothing is saved, since the state may be what caused it.
- Scenarios and `--scene field` have no menu and never save by themselves. In a scenario the
  `save` and `load` steps write beside the captures, in `scenarios/out/<name>/saves/`.
  `save.json` loads a ship half way through her start and captures her before and after.

## Known gaps

- The simulation goes on while the menu is open.
- The interval between saves is a constant, `App::kAutosaveSeconds`.
- A save whose ship can no longer be built, because her loadout's file is gone or broken, stops
  the game with a crash report. The menu checks mods, not their files. The save is left as it was.
- Where the player is, other than in the seat, is not saved.
- A save is written on the main thread, which will show once there are hundreds of ships.
- Bodies that a scenario or a debug key spawned are not saved.
- A ship is put back exactly where she was. Checking that place against other things there waits
  for there to be any (`docs/roadmap.md`, Leaving and returning).
