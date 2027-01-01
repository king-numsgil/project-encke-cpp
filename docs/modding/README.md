# Modding Encke

Encke's game is itself a mod, `mods/base`, written in C# against the same API as
any other. What it can do, yours can.

Start here:

1. [Your first mod](first-mod.md): from an empty folder to a line in the log.
2. [mod.json](mod-json.md): every key of the file that describes a mod.
3. [Using another mod](using-another-mod.md): calling its code, and versions.
4. [Pages for the ship's displays](display-pages.md): drawing in the cockpit.
5. [Rules, input and commands](simulation.md): a button that does something, and
   tuning values in JSON.
6. [Changing the game's data, and adding ships](patches.md): no code needed.
7. [Switches, gauges, and pages to touch](switches.md): knobs, the panels they are on, and
   the systems they work.
8. [Equipment that runs on the ship](modules.md): a module with power, cooling and
   behaviour of its own.
9. [An autopilot](autopilot.md): working the controls of the game's ships.
10. [Keeping state in a save](saves.md): what is saved without you, and saving the rest.
11. [Planets, moons and the way between them](bodies.md): adding a moon, where it is, and
    when a ship gets there.
12. [Pages that lay themselves out](layout.md): rows, wrapped text, buttons, lists that scroll,
    and fonts.

The mods these pages build are in [`examples/`](examples/), and are compiled and
loaded by Encke's own tests.

## What a mod can do today

It can write to the log, add pages and switches to the ship's displays, read the player's
controls, and run rules of its own at every step of the simulation, where it sees
how each ship moves and can work her controls. It can change the game's ships and scenes,
fit them with equipment of its own, add ships, planets and stars to the start of a
game, and keep its state in the player's saves. It cannot yet add an action, or put anything in the world later on. The API grows
with the game; [`docs/roadmap.md`](../roadmap.md) says in which order. Until version 1.0 a new minor version of it, 0.2 after 0.1, may
break mods made for the last.

Everything you can call is in the `Encke` namespace, and has a comment that your
editor shows as you type. The sources are in `managed/Encke.Api/`.

## Before you install someone else's

A mod is a program. It can do anything on your computer that you can, and Encke
does not and cannot restrain it. Install mods from people you trust.
