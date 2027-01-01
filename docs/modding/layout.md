# Pages that lay themselves out

An instrument is drawn by hand: you know where its needle goes. A screen with words and
buttons on it is easier to describe from the top down, and have placed. This guide builds
`lounge`, a screen with a heading, buttons for the music and a list of notices that scrolls. All of
it is in [`examples/lounge/`](examples/lounge/). To try it, copy that folder to `mods/`, build, and
pick WALL among a display's tabs. Read [Pages for the ship's displays](display-pages.md) before this.

## Fonts

A page can write in any TTF or OTF. Open it where you register your pages:

```csharp
DisplayFont plain = context.Displays.LoadFont("base:fonts/Sora-Regular.ttf");
DisplayFont heavy = context.Displays.LoadFont("base:fonts/Sora-SemiBold.ttf");
context.Displays.Register("wall", new WallPage(plain, heavy));
```

These two are the game's own, Sora, with the Latin letters alone. One of yours goes in your mod's
folder, as `fonts/mine.ttf`. See that its licence lets you pass it on, and put the licence
beside it. Every weight is a file of its own.

The letters of each height you use are kept in one image for all pages, so settle for a few
heights. `canvas.Text` takes a font too.

## A style

`LayoutStyle` is what your buttons, cards and text look like. Make one for all your pages and keep
it. What you leave out has a default:

```csharp
private readonly LayoutStyle _style = new()
{
    Font = plain,
    TextHeight = 26,
    Text = new Colour(244, 242, 255),
    Dim = new Colour(112, 100, 168),
    Surface = new Colour(19, 16, 34),
    Raised = new Colour(40, 33, 74),
    Accent = Gradient.Horizontal(new Colour(176, 62, 46), new Colour(84, 52, 196)),
    OnAccent = new Colour(255, 255, 255),
    Radius = 14,
};
```

A display glows, so all of it looks brighter than in a paint program. Keep backgrounds close to
black, and put bright letters on a darker button: dark ones on a bright button wash out.

## The page

```csharp
public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
{
    canvas.Rectangle(0, 0, canvas.Width, canvas.Height, Back);

    // Blocks go one under another, 16 units apart and 24 from the edges. They are
    // placed and drawn as this method ends, which is where the using does.
    using DisplayLayout ui = canvas.Layout(_style, gap: 16, padding: 24);

    // In a row they go beside one another. The text gets what the halo leaves.
    using (ui.Row(gap: 20))
    {
        ui.Part(_halo, 88, 88);
        using (ui.Column(width: BlockSize.Fill))
        {
            ui.Text("Vera Rubin", 46, font: heavy);
            ui.Text($"Under way at {ship.Held.Speed / 1000:F1} km/s", 24, Soft);
        }
    }
```

You say all of it again every frame, so what the page shows is always what the ship is
doing. There is nothing to keep up to date.

| Call | Is |
| --- | --- |
| `Column`, `Row` | a block with others in it, under one another or side by side |
| `Card` | a column with the style's filling, corners and padding |
| `Scroll` | a list: a column that scrolls |
| `Text` | text, on as many lines as it takes |
| `Button`, `Toggle`, `Choice` | buttons for a [knob](switches.md) |
| `Image` | a picture |
| `Space` | room |
| `Part` | a place for something you draw yourself |

Those with others in them are closed by their `using`, and so is the layout. Forget the `using`, and
what follows lands inside.

## Sizes

A block is as wide as the column it is in, and in a row as wide as its content. It is as high as
its content. To have it otherwise, give it a `width` or a `height`:

- a number is that many units;
- `BlockSize.Fill` is what the others leave, shared evenly if there are several, and
  `BlockSize.Share(2)` twice as much as one that fills;
- `BlockSize.Fit` is what its content takes.

Text wraps in the width it gets, and what is under it moves down. That is how one page does for a
wide display and a narrow one. What is too large for its room is drawn over its edge, so look at
your page on both.

## Buttons

A button turns a knob, and has the style's accent while the knob stands where it turns it.
`Choice` has one for each position, which does for tabs as well. `Toggle` is for a knob
that is on or off. The knob for the music comes with the patch `patches/music.json`:

```csharp
if (ship.Knob("lounge_music") is { } music)
{
    using (ui.Row(gap: 20))
    {
        ui.Text(music.Label);
        ui.Choice(music, width: BlockSize.Fill);
    }
}
```

## Lists

```csharp
using (ui.Scroll("notices", gap: 10))
{
    foreach ((string where, string what) in Notices)
    {
        using (ui.Card(gap: 2))
        {
            ui.Text(where, 22, Coral, font: heavy);
            ui.Text(what);
        }
    }
}
```

A list takes the height that is left. If it has more in it than that, the wheel scrolls it while it is
pointed at, and a bar at its right can be pressed above its handle or under it. What is out
of view is not drawn.

How far it is scrolled is part of the ship, as the page on the display is. Everyone aboard sees
the same, and it is saved, by the list's name. Keep the name, and do not make up new ones as the
game runs: a display remembers 32 lists.

## Drawing a part yourself

`Part` leaves room for an `IDisplayPart` of yours and tells it where that is. The lounge's logo is
one, a few discs over one another. Make it once and keep it, like the page.

Or draw on the canvas as usual: what you draw before the layout is under it, as the page's background
is here, and what you draw after it is closed is over it.
