namespace Encke;

/// <summary>The tabs along a display's bottom edge, one for each page, and the dot where the player points.</summary>
internal static class DisplayTabs
{
    /// <summary>Of the display's height.</summary>
    public const float Height = 52;

    // The narrowest a tab gets before some are left out, 3.75 cm on a front
    // seat's display.
    private const float Narrowest = 96;
    private const float Widest = 256;
    private const float Gap = 4;
    private const float TextHeight = 24;

    // The ring where the player points, in the units of a display this many
    // metres high, a front seat's.
    private const double PointerHeight = 0.2;
    private const float PointerRadius = 5;
    private const float PointerLine = 4;

    // What a character takes, of the text's height, a little over the font's.
    private const float CharacterWidth = 0.56f;

    private static readonly Colour s_back = new(4, 10, 12);
    private static readonly Colour s_tab = new(16, 34, 40);
    private static readonly Colour s_pointed = new(34, 70, 80);
    private static readonly Colour s_dim = new(110, 150, 158);
    private static readonly Colour s_text = new(195, 249, 255);

    /// <summary>Draws them under the page.</summary>
    /// <param name="canvas">What to draw on.</param>
    /// <param name="pages">Every page of the board.</param>
    /// <param name="tabs">Which of them have a tab here, in order.</param>
    /// <param name="shown">The place among <paramref name="tabs"/> of the one shown, or -1.</param>
    public static void Draw(DisplayCanvas canvas, IReadOnlyList<RegisteredPage> pages, List<int> tabs, int shown)
    {
        float y = canvas.Height;
        canvas.Rectangle(0, y, canvas.Width, Height, s_back);
        if (tabs.Count == 0)
        {
            return;
        }

        int fit = Math.Max(1, (int)(canvas.Width / Narrowest));
        if (tabs.Count <= fit)
        {
            // A panel's few do not stretch over all of it.
            float width = Math.Min(canvas.Width / tabs.Count, Widest);
            for (int i = 0; i < tabs.Count; ++i)
            {
                Tab(canvas, i * width, y, width, pages[tabs[i]].Label, tabs[i], i == shown);
            }
            return;
        }

        // Too many: those about the one shown, between two that go one back
        // and one on.
        int between = Math.Max(1, fit - 2);
        int first = Math.Clamp(shown - between / 2, 0, tabs.Count - between);
        float narrow = canvas.Width / (between + 2);
        int back = shown <= 0 ? tabs.Count - 1 : shown - 1;
        int on = (shown + 1) % tabs.Count;
        Tab(canvas, 0, y, narrow, "<", tabs[back], false);
        for (int i = 0; i < between; ++i)
        {
            Tab(canvas, (i + 1) * narrow, y, narrow, pages[tabs[first + i]].Label, tabs[first + i], first + i == shown);
        }
        Tab(canvas, (between + 1) * narrow, y, narrow, ">", tabs[on], false);
    }

    /// <summary>
    /// A ring where the player points, over everything: as wide on a small panel
    /// as on a large display, about 5 mm.
    /// </summary>
    /// <param name="canvas">What to draw on.</param>
    /// <param name="metres">The height of the whole display.</param>
    /// <param name="edged">With a dark edge, to show on a panel's lit buttons.</param>
    public static void DrawPointer(DisplayCanvas canvas, double metres, bool edged)
    {
        if (canvas.Pointer is { } at)
        {
            // Its line grows more slowly than the ring, so that where it covers
            // most of a button, the button's text shows through.
            float larger = (float)(PointerHeight / metres);
            float radius = PointerRadius * larger;
            float line = PointerLine * MathF.Sqrt(larger);
            if (edged)
            {
                // Half a line out on either side.
                canvas.Arc(at.X, at.Y, radius, 0, 360, 2 * line, s_back);
            }
            canvas.Arc(at.X, at.Y, radius, 0, 360, line, s_text);
        }
    }

    private static void Tab(DisplayCanvas canvas, float x, float y, float width, string label, int page, bool shown)
    {
        bool pointed = canvas.TouchPage(x, y, width, Height, page);
        float left = x + Gap / 2;
        float across = width - Gap;
        canvas.Rectangle(left, y + Gap, across, Height - 2 * Gap, pointed ? s_pointed : s_tab);
        if (shown)
        {
            canvas.Rectangle(left, y + Gap, across, 4, s_text);
        }
        int most = Math.Max(1, (int)(across / (CharacterWidth * TextHeight)));
        canvas.AddText(x + width / 2, y + (Height - TextHeight) / 2 + 1, label.AsSpan(0, Math.Min(label.Length, most)), TextHeight,
            shown || pointed ? s_text : s_dim, TextAlign.Centre);
    }
}
