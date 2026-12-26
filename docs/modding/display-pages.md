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
        // To everyone else the page is "gauge:speed".
        context.Displays.Register("speed", new SpeedPage());
        context.Displays.ShowAtStart("seat_left", "gauge:speed");
    }
}
```

It is a class of its own, apart from the `IMod` that a mod may also have, and from
the `ISimMod` with its [rules](simulation.md). When Encke has multiplayer, a server
will never create `IClientMod`, since nobody looks at it. A mod that only draws,
like this one, needs neither of the others.

- `Register` adds a page. The pilot can bring it up on any display: **7**, **8**
  and **9** step the left, the centre and the right one through every page of
  every mod.
- `ShowAtStart` puts it on a display from the start. The pilot's seat has
  `seat_left`, `seat_centre` and `seat_right`. If two mods want the same one, the
  last to load wins; leave this out if your page need not be there from the start.

## The page

```csharp
internal sealed class SpeedPage : IDisplayPage
{
    // Degrees clockwise from straight up: from the lower left, over the top,
    // to the lower right.
    private const float From = -120;
    private const float To = 120;
    private const double FullScale = 1000;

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
    }
}
```

## Drawing

Every display is 512 units high, whatever its resolution, and the torchship's are
512 wide too. Positions start at the top left, x to the right and **y down**.
Angles are degrees clockwise from straight up, as on a clock.

| Call | Draws |
| --- | --- |
| `Clear(colour)` | nothing: empties the display and sets its colour, black otherwise |
| `Line(x0, y0, x1, y1, width, colour)` | a straight line |
| `Rectangle(x, y, width, height, colour)` | a filled rectangle; a negative width reaches left |
| `Outline(x, y, width, height, lineWidth, colour)` | a rectangle's edge, inside it |
| `Arc(x, y, radius, from, to, lineWidth, colour)` | part of a circle about x, y |
| `Text(x, y, text, height, colour, align)` | one line of text, its top at y |

Later calls cover earlier ones. Colours are the usual 0 to 255, as in a paint
program, with an optional opacity. There is one font, with the characters of a US
keyboard.

## What the ship tells you

`ShipInstruments` has the same readings twice. `Live` is this instant, for bars and
needles. `Held` is taken ten times a second, for figures: a number that changes
sixty times a second is a blur. `ShipReadings` has speed, altitude, throttle, turn
rates and the rest; your editor shows each one's unit.

The game's own pages, in `mods/base/Pages`, are drawn with nothing but this.

## Two rules

**Make no garbage.** `Draw` runs every frame, and memory allocated there has to be
collected, which shows as a stutter. Drawing allocates nothing, and nor does
`$"{speed:F1}"` written straight into `Text`. Keep what you build, such as a list,
in a field and use it again; avoid `string.Format`, `+` on strings, and LINQ.

**Do not throw.** An exception in a page stops the game. It leaves a crash report
that names the mod, the page, the line of your code, the ship's readings and what
the page had drawn until then, in `%APPDATA%\encke\crashes`. Ship your mod's
`.pdb` file beside its DLL, as the build does, or the report cannot name the line.
