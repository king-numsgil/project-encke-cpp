# Pages for the ship's displays

The displays under the dome show pages, and a mod can add its own. This guide
builds `gauge`, a dial of the ship's speed. All of it is in
[`examples/gauge/`](examples/gauge/); to see it fly, copy that folder to `mods/`,
build, and run. Read [Your first mod](first-mod.md) before this.

## The client half

A page is something the player sees, so it belongs to a mod's client half: a
public class implementing `IClientMod`.

```csharp
public sealed class GaugeClientMod : IClientMod
{
    public void OnClientStart(ClientContext context)
    {
        // To everyone else the page is "gauge:speed". The patch in patches/
        // puts it on the pilot's left display.
        context.Displays.Register("speed", new SpeedPage());
    }
}
```

It is a class of its own, apart from the `IMod` that a mod may also have, and from
the `ISimMod` with its [rules](simulation.md). When Encke has multiplayer, a server
will never create `IClientMod`, since nobody looks at it. A mod that only draws,
like this one, needs neither of the others.

`Register` adds a page. The pilot can bring it up on any of their displays: each has a
tab for every page of every mod along its bottom edge, labelled with the page's name,
and **7**, **8** and **9** step the left, the centre and the right one through them.
Your own code can do the same with `ShowNext`. The Vera Rubin's displays are dark until
her power is started: the battery is on the pilot's left armrest, the MFD power on the right one, and
the rest on the left control panel ([Ship systems](../ship-systems.md)).

## Showing it from the start

Which displays a ship has, and the page each starts with, is in the ship's file,
such as [`ships/vera_rubin.json`](../../mods/base/ships/vera_rubin.json):

```json
"pilot_mfd_left": { "model": "pilot_seat", "screen": "seat_left", "width": 0.19, "height": 0.2, "page": "base:power", "power": ["avionics_live", "pilot_mfd_power"] }
```

`power` is explained in [Switches](switches.md).

So to be there from the start, a page needs a [patch](patches.md). This is
`patches/pilot_mfd_left.json`, for which `mod.json` has `base` in its `dependencies`:

```json
{
    "target": "base:ships/vera_rubin.json",
    "changes": [
        { "op": "replace", "path": "/displays/pilot_mfd_left/page", "value": "gauge:speed" }
    ]
}
```

A page that no mod has stops the game as it begins, with a report that says which
display wanted it. Leave the patch out if your page need not be there at once.

What a display shows is part of the ship. Everyone aboard sees the same page on it,
and the copilot's displays, `copilot_mfd_left` and so on, are apart from the pilot's.

## The page

```csharp
internal sealed class SpeedPage : IDisplayPage
{
    // Degrees clockwise from straight up: from the lower left, over the top,
    // to the lower right.
    private const float From = -120;
    private const float To = 120;
    private const double FullScale = 10000;

    private static readonly Colour Dim = new(70, 90, 100);
    private static readonly Colour Bright = new(255, 200, 80);

    // Called every frame for each display that shows the page. The canvas
    // starts empty, so everything is drawn anew.
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        float x = canvas.Width / 2;
        float y = canvas.Height / 2;

        // The dial, and over it as much of it as the speed fills. What moves
        // uses the live readings.
        float filled = (float)Math.Clamp(ship.Live.Speed / FullScale, 0, 1);
        canvas.Arc(x, y, 180, From, To, 6, Dim);
        canvas.Arc(x, y, 180, From, From + filled * (To - From), 18, Bright);

        // Figures use the held ones, which change slowly enough to read.
        canvas.Text(x, y - 40, $"{ship.Held.Speed:F1}", 80, Bright, TextAlign.Centre);
        canvas.Text(x, y + 50, "m/s", 40, Dim, TextAlign.Centre);

        // The orbit is there wherever something pulls on her. Its distances are from
        // the planet's centre.
        if (ship.Held.Orbit is { } orbit)
        {
            double lowest = orbit.Periapsis - ship.Held.BodyRadius;
            canvas.Text(x, y + 130, $"lowest {lowest / 1000:F1} km", 36, Dim, TextAlign.Centre);
        }
    }
}
```

## Drawing

Every display is 512 units high, whatever its resolution. The tabs have the lowest 52,
and your page the 460 above them, `canvas.Height`. It is as wide as its
proportions make it: the Vera Rubin's centre ones 768, those beside them 486, and the
torchship's 512. Your page can end up on any of them, so lay it out by
`canvas.Width`. Positions start at the top left, x to the right and **y down**.
Angles are degrees clockwise from straight up, as on a clock.

| Call | Draws |
| --- | --- |
| `Clear(colour)` | nothing: empties the display and sets its colour, black otherwise |
| `Line(x0, y0, x1, y1, width, colour)` | a straight line |
| `Rectangle(x, y, width, height, fill, radius)` | a rectangle filled with a colour or a gradient; a negative width reaches left |
| `Outline(x, y, width, height, lineWidth, colour, radius)` | a rectangle's edge, inside it |
| `Arc(x, y, radius, from, to, lineWidth, colour)` | part of a circle about x, y |
| `Text(x, y, text, height, colour, align, font)` | one line of text, its top at y |
| `Image(x, y, width, height, image, radius, tint)` | a picture, stretched over the rectangle |
| `Clip(x, y, width, height)` | nothing: limits what follows to the rectangle |

`radius` rounds the corners, and can be left out for square ones.

`Touch` makes part of a page something to press: see [Switches](switches.md).

Later calls cover earlier ones. Colours are the usual 0 to 255, as in a paint
program, with an optional opacity. The displays' own font has the characters of a US
keyboard, all as wide. `TextWidth` says how wide a text comes out.

To write in another font, and to have rows, wrapped text, buttons and lists placed for you, go on
to [Pages that lay themselves out](layout.md).

## Pictures, gradients and clips

Not every screen is an instrument. [`examples/poster/`](examples/poster/) is a board that
welcomes people aboard, and uses all that the gauge has no need of. To try it, copy that
folder to `mods/`, build, and pick WELCOME among a display's tabs.

**A picture** is a PNG or JPG in your mod's folder. Load it where you register your pages,
and give it to the page:

```csharp
public void OnClientStart(ClientContext context)
{
    // A mistake in the file's name stops the game here, and not when somebody
    // first looks at the page.
    DisplayImage patch = context.Displays.LoadImage("images/patch.png");
    context.Displays.Register("welcome", new WelcomePage(patch));
}
```

It comes in with the ship's models, and until then `Image` draws nothing. `Width` and `Height`
are there from the start, to keep its proportions:

```csharp
float wide = High * patch.Width / patch.Height;
canvas.Image(Margin, Margin, wide, High, patch);
```

Every picture stays in video memory while the game runs, 5 MB for one of 1024 by 1024, and it
can have 4096 texels each way. A display is 512 texels high, so few need more than that. A
`tint` multiplies the picture's colours: draw an icon in white, and it can have any.

**A gradient** goes where a rectangle's colour would: `Gradient.Vertical(top, bottom)`,
`Gradient.Horizontal(left, right)` or `Gradient.Angled(angle, from, to)`. To fade something out,
go to the same colour with no opacity:

```csharp
canvas.Rectangle(x, y, width, RowHeight, Gradient.Horizontal(Violet.WithAlpha(110), Violet.WithAlpha(0)), 12);
```

What is see-through mixes the way light does. A light colour over a dark one comes out
brighter than a paint program shows it, so start with little opacity.

**A clip** cuts off what reaches out of a rectangle, for a list that is longer than its frame. It
holds for what is drawn between the braces:

```csharp
using (canvas.Clip(Margin + 2, top + 2, width - 4, height - 4))
{
    // Rows, as many as there are.
}
```

One in another leaves what both have in common, and what is cut off cannot be touched either.
Its own corners are square.

## What the ship tells you

`ShipInstruments` has the same readings twice. `Live` is this instant, for bars and
needles. `Held` is taken ten times a second, for figures: a number that changes
sixty times a second is a blur. `ShipReadings` has speed, altitude, throttle, turn
rates and the rest; your editor shows each one's unit.

`ShipReadings.Orbit` is the path she takes with her engines off: how low and how high it
goes, how long until each, its period and its tilt. It is null where nothing pulls on her.
`DistanceAt` gives the points to draw it from; the game's `OrbitPage.cs` does that. It is
worked out each time you ask, so ask once in a `Draw`. For anything else that falls,
`Orbit.From` makes one of a place and a velocity about a planet's centre. On an orbit that
is all but round, the lowest and the highest point mean little, and jump about.

Where the moons are, and whether she is on her way to one, is in
[Planets, moons and the way between them](bodies.md).

The game's own pages, in `mods/base/Pages`, are drawn with nothing but this.

## Three rules

**Keep nothing about one display.** Your page is one object, drawn on every display
that shows it, so a field that says how it is set up would set up all of them.

**Make no garbage.** `Draw` runs every frame, and memory allocated there has to be
collected, which shows as a stutter. Drawing allocates nothing, and nor does
`$"{speed:F1}"` written straight into `Text`. Keep what you build, such as a list,
in a field and use it again; avoid `string.Format`, `+` on strings, and LINQ.

**Do not throw.** An exception in a page stops the game. It leaves a crash report
that names the mod, the page, the line of your code, the ship's readings and what
the page had drawn until then, in `%APPDATA%\encke\crashes`. Ship your mod's
`.pdb` file beside its DLL, as the build does, or the report cannot name the line.
