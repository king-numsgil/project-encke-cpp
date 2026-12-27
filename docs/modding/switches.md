# Switches, and pages to touch

A ship has **knobs**: whatever can be set by hand, such as a switch with two
positions or a selector with more. This guide builds `dimmer`, a page whose
brightness is a knob, on the pilot's armrest and on the page itself. All of it is in
[`examples/dimmer/`](examples/dimmer/). Read [Pages for the ship's
displays](display-pages.md) and [patches](patches.md) before this.

## A knob

Knobs are in the ship's file, under `knobs`. This patch adds one to the Vera Rubin, and
puts it on a control panel:

```json
{
    "target": "base:ships/vera_rubin.json",
    "changes": [
        {
            "op": "add",
            "path": "/knobs/dimmer_speed_light",
            "value": { "label": "SPEED LIGHT", "positions": ["OFF", "LOW", "HIGH"], "start": "LOW" }
        },
        { "op": "add", "path": "/displays/pilot_armrest_right/knobs/-", "value": "dimmer_speed_light" }
    ]
}
```

| Key | What it is |
| --- | --- |
| `label` | what a panel writes beside it, for people |
| `positions` | the names of what it can be set to, two at least; the first is off |
| `start` | the one it is in as the game begins |

The knob's name is how everything finds it. All mods share a ship's knobs, so begin
yours with your mod's id.

A **control panel** is a display with a list of `knobs`. The game's page
`base:switches` draws a row for each of them, and grows with the list: the small panels on
the armrests have room for two or three.

## Reading it

A page asks the ship it draws for, by name:

```csharp
// Null on a ship that the patch does not change.
Knob? light = ship.Knob("dimmer_speed_light");
```

`Position` is the name of the one it is in, `Index` its number from 0, and `IsOn` whether
it is in any but the first. In the simulation half, `SimShip.Knob` gives the same.

## Something to press

`Touch` makes a rectangle of a page turn a knob to a position. It draws nothing and
says whether the player points there, so that the button can light up:

```csharp
bool pointed = canvas.Touch(x, 320, 200, 90, light, "HIGH");
canvas.Rectangle(x, 320, 200, 90, pointed ? new Colour(90, 80, 50) : new Colour(45, 40, 25));
```

The player presses with the left mouse button what is in the middle of their view, or,
having let go of the mouse with **Alt**, what is under its cursor. They reach only the
displays of the seat they are in.

A press is a command, so the knob turns at the next step of the simulation, for
everyone aboard. A page never changes one itself.

## A panel page of your own

`context.Displays.RegisterPanel("name", page)` adds a page for control panels. It draws
from `canvas.Knobs`, the knobs of the panel it is on. A panel has no tabs, so it has all
512 units of the height, where a display's page has 460.

## Power

A display, or a dome in the ship's `domes`, may have a list called `power`: the knobs that
must all be on for it to be lit. One without the list always is. Until ships have a power
system, that is all the Vera Rubin's battery does.

A knob that is not declared, or a start that is not one of the positions, stops the game
as it begins, with a report that names it.
