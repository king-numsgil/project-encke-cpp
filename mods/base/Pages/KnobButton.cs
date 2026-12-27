namespace Encke.Base.Pages;

/// <summary>A button that turns a knob to one of its positions, as every panel of the game draws it.</summary>
internal static class KnobButton
{
    // A character's width, of the text's height.
    private const float CharacterWidth = 0.56f;

    private static readonly Colour s_button = new(16, 34, 40);
    private static readonly Colour s_pointed = new(34, 70, 80);
    private static readonly Colour s_dark = new(4, 10, 12);

    /// <summary>Of a position that is off, while the knob stands in it: never green.</summary>
    public static readonly Colour Off = new(150, 170, 176);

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
    /// <param name="lit">What it is filled with while the knob stands there.</param>
    public static void Draw(DisplayCanvas canvas, float x, float y, float width, float height, float edge, float text, Knob knob, int index, Colour lit)
    {
        string position = knob.Positions[index];
        bool pointed = canvas.Touch(x, y, width, height, knob, position);
        bool stands = knob.Index == index;
        canvas.Rectangle(x, y, width, height, stands ? lit : pointed ? s_pointed : s_button);
        canvas.Outline(x, y, width, height, edge, pointed ? Style.Text : Style.Dim);
        canvas.Text(x + width / 2, y + (height - text) / 2, position, text, stands ? s_dark : Style.Dim, TextAlign.Centre);
    }
}
