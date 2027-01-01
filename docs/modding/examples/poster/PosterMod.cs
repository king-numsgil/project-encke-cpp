using Encke;

namespace Poster;

// A page that is no instrument: a board to welcome people aboard. It has a picture,
// gradients, round corners, and a list that is cut off where its frame ends.
public sealed class PosterClientMod : IClientMod
{
    public void OnClientStart(ClientContext context)
    {
        // A mistake in the file's name stops the game here, and not when somebody
        // first looks at the page.
        DisplayImage patch = context.Displays.LoadImage("images/patch.png");
        context.Displays.Register("welcome", new WelcomePage(patch));
    }
}

internal sealed class WelcomePage(DisplayImage patch) : IDisplayPage
{
    private const float Margin = 24;
    private const float Corner = 18;
    private const float RowHeight = 64;

    private static readonly Colour Night = new(24, 20, 58);
    private static readonly Colour Deep = new(6, 8, 20);
    private static readonly Colour Card = new(124, 92, 255, 14);
    private static readonly Colour Edge = new(150, 140, 230);
    private static readonly Colour Coral = new(255, 122, 92);
    private static readonly Colour Violet = new(124, 92, 255);
    private static readonly Colour Bright = new(244, 242, 255);
    private static readonly Colour Soft = new(168, 164, 205);

    private static readonly (string Name, string What)[] Notices =
    [
        ("GALLEY", "Dumplings tonight"),
        ("GYM", "Mind the third treadmill"),
        ("CINEMA", "Two votes short of a film"),
        ("LAUNDRY", "Whose are the green socks?"),
        ("GARDEN", "The first tomatoes are in"),
    ];

    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        // Behind everything, a gradient over the whole page.
        canvas.Rectangle(0, 0, canvas.Width, canvas.Height, Gradient.Vertical(Night, Deep));

        // The patch keeps its proportions: as wide for its height as the file is.
        const float High = 120;
        float wide = High * patch.Width / patch.Height;
        canvas.Image(Margin, Margin, wide, High, patch);

        // A radius of half the height makes a bar with round ends.
        float x = Margin + wide + Margin;
        canvas.Text(x, Margin + 8, "VERA RUBIN", 52, Bright);
        canvas.Text(x, Margin + 64, "Welcome aboard", 28, Soft);
        canvas.Rectangle(x, Margin + 104, canvas.Width - Margin - x, 10, Gradient.Horizontal(Coral, Violet), radius: 5);

        // The list's frame. An outline with the radius of what it goes round fits it.
        float top = Margin + High + Margin;
        float width = canvas.Width - 2 * Margin;
        float height = canvas.Height - top - Margin;
        canvas.Rectangle(Margin, top, width, height, Card, Corner);
        canvas.Outline(Margin, top, width, height, 2, Edge, Corner);

        // There are more notices than there is room for. What is drawn between the
        // braces shows in the frame alone, so the last is cut off and not drawn over
        // the margin.
        using (canvas.Clip(Margin + 2, top + 2, width - 4, height - 4))
        {
            float y = top + 14;
            foreach ((string name, string what) in Notices)
            {
                Notice(canvas, Margin + 14, y, width - 28, name, what);
                y += RowHeight + 10;
            }
        }
    }

    private void Notice(DisplayCanvas canvas, float x, float y, float width, string name, string what)
    {
        // One that fades out to the right: to the same colour, but clear.
        canvas.Rectangle(x, y, width, RowHeight, Gradient.Horizontal(Violet.WithAlpha(110), Violet.WithAlpha(0)), 12);

        // The patch again, small, tinted and with corners of its own.
        canvas.Image(x + 10, y + 10, 44, 44, patch, 10, Coral);
        canvas.Text(x + 68, y + 8, name, 22, Coral);
        canvas.Text(x + 68, y + 32, what, 24, Bright);
    }
}
