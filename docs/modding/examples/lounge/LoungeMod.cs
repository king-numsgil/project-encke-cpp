using Encke;

namespace Lounge;

// A screen that lays itself out: a heading, buttons for the music and a list of notices
// that scrolls. The page says what there is, and nowhere where it goes.
public sealed class LoungeClientMod : IClientMod
{
    public void OnClientStart(ClientContext context)
    {
        // The game's own typeface. A font of yours goes in your mod's folder, with its
        // licence beside it.
        DisplayFont plain = context.Displays.LoadFont("base:fonts/Sora-Regular.ttf");
        DisplayFont heavy = context.Displays.LoadFont("base:fonts/Sora-SemiBold.ttf");
        context.Displays.Register("wall", new WallPage(plain, heavy));
    }
}

internal sealed class WallPage(DisplayFont plain, DisplayFont heavy) : IDisplayPage
{
    private static readonly Colour Coral = new(255, 122, 92);
    private static readonly Colour Violet = new(124, 92, 255);
    private static readonly Colour Soft = new(176, 170, 208);
    private static readonly Fill Back = Gradient.Vertical(new Colour(9, 7, 18), new Colour(3, 3, 7));

    // Made once, for every page of the mod: what its buttons, cards and text look like.
    // A display glows, so all of it looks brighter than in a paint program. Bright letters
    // on a darker button stay easy to read, and dark ones on a bright button do not.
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

    private readonly Halo _halo = new();

    private static readonly (string Where, string What)[] Notices =
    [
        ("Galley", "Dumplings tonight. Whoever took the good ladle, bring it back and nobody will ask."),
        ("Gym", "Mind the third treadmill."),
        ("Cinema", "Two votes short of a film. It has been the one with the shark four times."),
        ("Laundry", "Whose are the green socks?"),
        ("Garden", "The first tomatoes are in. There are eleven, so please take half of one."),
        ("Observatory", "Open to all while the engines are off. Dress warmly, and leave the lights as they are."),
    ];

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

        // Null on a ship that the patch does not change.
        if (ship.Knob("lounge_music") is { } music)
        {
            using (ui.Row(gap: 20))
            {
                ui.Text(music.Label);
                ui.Choice(music, width: BlockSize.Fill);
            }
        }

        // A list takes the height that is left, and scrolls if it has more in it. Each
        // card is as high as its text needs at the width of this display.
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
    }

    // What no block can do is drawn by hand, in the place that the layout finds for it: a
    // bright disc in the middle of a glow that is hard to see.
    private sealed class Halo : IDisplayPart
    {
        private const int Rings = 8;

        public void Draw(DisplayCanvas canvas, float x, float y, float width, float height)
        {
            float middleX = x + width / 2;
            float middleY = y + height / 2;
            float reach = Math.Min(width, height) / 2;

            // Discs over one another, each a little smaller: the glow grows toward the
            // middle. One as thick as it is wide has its line at half its radius.
            for (int i = 0; i < Rings; ++i)
            {
                float radius = reach * (1 - 0.6f * i / Rings);
                canvas.Arc(middleX, middleY, radius / 2, 0, 360, radius, Violet.WithAlpha(2));
            }
            float disc = 0.3f * reach;
            canvas.Arc(middleX, middleY, disc / 2, 0, 360, disc, new Colour(255, 244, 236));
        }
    }
}
