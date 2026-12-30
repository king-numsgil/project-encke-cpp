namespace Encke.Base.Pages;

/// <summary>A button that turns a knob to one of its positions, as every panel of the game draws it.</summary>
internal static class KnobButton
{
    // A character's width, of the text's height.
    private const float CharacterWidth = 0.56f;

    private static readonly Colour s_button = new(16, 34, 40);
    private static readonly Colour s_pointed = new(34, 70, 80);

    // How much of its colour fills a button that is lit.
    private const float FillShare = 0.25f;

    /// <summary>Of a position that is off, while the knob stands in it: never green.</summary>
    public static readonly Colour Off = new(215, 228, 232);

    /// <summary>How high text of so many characters may be, to fit in a width.</summary>
    /// <param name="characters">How many.</param>
    /// <param name="width">What there is room for.</param>
    public static float TextFor(int characters, float width) => width / (CharacterWidth * characters);

    /// <summary>Draws it, filled while the knob stands in its position, and makes it something to press.</summary>
    /// <param name="canvas">What to draw on.</param>
    /// <param name="x">Its left edge.</param>
    /// <param name="y">Its top edge.</param>
    /// <param name="width">How wide it is.</param>
    /// <param name="height">How high it is.</param>
    /// <param name="edge">The width of its edge.</param>
    /// <param name="text">The height of what is written on it, the position's name.</param>
    /// <param name="knob">What it turns.</param>
    /// <param name="index">Which of the knob's positions it is for.</param>
    /// <param name="lit">Its colour while the knob stands there: of its text and edge, and darker of its fill.</param>
    public static void Draw(DisplayCanvas canvas, float x, float y, float width, float height, float edge, float text, Knob knob, int index, Colour lit)
    {
        string position = knob.Positions[index];
        bool pointed = canvas.Touch(x, y, width, height, knob, position);
        Face(canvas, x, y, width, height, edge, text, position, knob.Index == index, pointed, lit);
    }

    /// <summary>
    /// Draws one button for a knob of two positions, with the knob's own label on
    /// it. It turns the knob to whichever it is not in, and is filled while that is on.
    /// </summary>
    /// <param name="canvas">What to draw on.</param>
    /// <param name="x">Its left edge.</param>
    /// <param name="y">Its top edge.</param>
    /// <param name="width">How wide it is.</param>
    /// <param name="height">How high it is.</param>
    /// <param name="edge">The width of its edge.</param>
    /// <param name="text">The height of the label.</param>
    /// <param name="knob">What it turns.</param>
    /// <param name="lit">Its colour while the knob is on, as for <see cref="Draw"/>.</param>
    public static void Toggle(DisplayCanvas canvas, float x, float y, float width, float height, float edge, float text, Knob knob, Colour lit)
    {
        bool pointed = canvas.Touch(x, y, width, height, knob, knob.Positions[knob.IsOn ? 0 : 1]);
        Face(canvas, x, y, width, height, edge, text, knob.Label, knob.IsOn, pointed, lit);
    }

    /// <summary>
    /// Draws one of several boxes that are checked each on its own, for a knob with a
    /// position for every set of them. It is filled while checked.
    /// </summary>
    /// <param name="canvas">What to draw on.</param>
    /// <param name="x">Its left edge.</param>
    /// <param name="y">Its top edge.</param>
    /// <param name="width">How wide it is.</param>
    /// <param name="height">How high it is.</param>
    /// <param name="edge">The width of its edge.</param>
    /// <param name="text">The height of the label.</param>
    /// <param name="knob">What it turns.</param>
    /// <param name="to">The position with this box changed, and the others as they are.</param>
    /// <param name="label">What is written on it.</param>
    /// <param name="isChecked">Whether it is.</param>
    /// <param name="lit">Its colour while checked, as for <see cref="Draw"/>.</param>
    public static void Check(
        DisplayCanvas canvas, float x, float y, float width, float height, float edge, float text, Knob knob, string to, string label, bool isChecked, Colour lit)
    {
        bool pointed = canvas.Touch(x, y, width, height, knob, to);
        Face(canvas, x, y, width, height, edge, text, label, isChecked, pointed, lit);
    }

    /// <summary>Draws one button that turns a knob on by some positions, and stops at its ends.</summary>
    /// <param name="canvas">What to draw on.</param>
    /// <param name="x">Its left edge.</param>
    /// <param name="y">Its top edge.</param>
    /// <param name="width">How wide it is.</param>
    /// <param name="height">How high it is.</param>
    /// <param name="edge">The width of its edge.</param>
    /// <param name="text">The height of the sign.</param>
    /// <param name="knob">What it turns.</param>
    /// <param name="by">How many positions on, or back if under 0.</param>
    /// <param name="sign">What is written on it.</param>
    public static void Step(DisplayCanvas canvas, float x, float y, float width, float height, float edge, float text, Knob knob, int by, string sign)
    {
        int to = Math.Clamp(knob.Index + by, 0, knob.Positions.Count - 1);
        bool pointed = canvas.Touch(x, y, width, height, knob, knob.Positions[to]);
        Face(canvas, x, y, width, height, edge, text, sign, false, pointed, default);
    }

    /// <summary>
    /// Draws a button under a guard, for a knob whose positions are shut, open and
    /// on: the first press only opens it, and one more after that shuts it again.
    /// </summary>
    /// <param name="canvas">What to draw on.</param>
    /// <param name="x">Its left edge.</param>
    /// <param name="y">Its top edge.</param>
    /// <param name="width">How wide it is.</param>
    /// <param name="height">How high it is.</param>
    /// <param name="edge">The width of its edge.</param>
    /// <param name="text">The height of the knob's label.</param>
    /// <param name="knob">What it turns.</param>
    public static void Guarded(DisplayCanvas canvas, float x, float y, float width, float height, float edge, float text, Knob knob)
    {
        bool pointed = canvas.Touch(x, y, width, height, knob, knob.Positions[(knob.Index + 1) % knob.Positions.Count]);
        bool on = knob.Index == knob.Positions.Count - 1;
        Face(canvas, x, y, width, height, edge, text, knob.Label, on, pointed, Style.Danger);
        if (knob.Index == 0)
        {
            // The guard: bars over it.
            for (float bar = x + 0.2f * width; bar < x + 0.9f * width; bar += 0.2f * width)
            {
                canvas.Line(bar, y, bar, y + height, 2, Style.Danger);
            }
        }
        else if (!on)
        {
            canvas.Outline(x, y, width, height, 1.5f * edge, Style.Danger);
        }
    }

    /// <summary>Draws one that turns nothing, greyed out, for a control that is not there yet.</summary>
    /// <param name="canvas">What to draw on.</param>
    /// <param name="x">Its left edge.</param>
    /// <param name="y">Its top edge.</param>
    /// <param name="width">How wide it is.</param>
    /// <param name="height">How high it is.</param>
    /// <param name="edge">The width of its edge.</param>
    /// <param name="text">The height of what is written on it.</param>
    /// <param name="label">What that is.</param>
    public static void Blank(DisplayCanvas canvas, float x, float y, float width, float height, float edge, float text, string label)
    {
        canvas.Outline(x, y, width, height, edge, Style.Absent);
        canvas.Text(x + width / 2, y + (height - text) / 2, label, text, Style.Absent, TextAlign.Centre);
    }

    private static void Face(
        DisplayCanvas canvas, float x, float y, float width, float height, float edge, float text, string label, bool filled, bool pointed, Colour lit)
    {
        // Bright on dark either way: dark letters on a bright button wash out, as a
        // panel seen from the seat averages their thin strokes with the glow.
        canvas.Rectangle(x, y, width, height, filled ? Tint(lit) : pointed ? s_pointed : s_button);
        canvas.Outline(x, y, width, height, filled ? 1.5f * edge : edge, pointed ? Style.Text : filled ? lit : Style.Dim);
        canvas.Text(x + width / 2, y + (height - text) / 2, label, text, filled ? lit : Style.Dim, TextAlign.Centre);
    }

    private static Colour Tint(Colour lit) => new((byte)(lit.R * FillShare), (byte)(lit.G * FillShare), (byte)(lit.B * FillShare));
}
