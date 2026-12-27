namespace Encke.Base.Pages;

/// <summary>
/// A control panel of switches: a row for each of the panel's knobs, with a
/// button for each position it has. Which knobs those are is in the ship's file,
/// so this one page is on every such panel.
/// </summary>
internal sealed class SwitchesPage : IDisplayPage
{
    private const float Gap = 16;
    private const float LabelHeight = 62;
    private const float ButtonText = 62;

    // A character's width, of the text's height.
    private const float CharacterWidth = 0.56f;

    // An armrest's panel is a ninth the size of a display, so its lines are thick.
    private const float Edge = 8;

    private static readonly Colour s_button = new(16, 34, 40);
    private static readonly Colour s_pointed = new(34, 70, 80);
    private static readonly Colour s_off = new(150, 170, 176);
    private static readonly Colour s_dark = new(4, 10, 12);

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(Style.Back);
        float row = canvas.Height / Math.Max(1, canvas.Knobs.Count);
        for (int i = 0; i < canvas.Knobs.Count; ++i)
        {
            Row(canvas, canvas.Knobs[i], i * row, row);
        }
    }

    private static void Row(DisplayCanvas canvas, Knob knob, float top, float height)
    {
        canvas.Text(canvas.Width / 2, top + Gap / 2, knob.Label, LabelHeight, Style.Text, TextAlign.Centre);

        float y = top + Gap / 2 + LabelHeight + Gap / 2;
        float high = Math.Min(top + height - Gap - y, 200);
        float wide = (canvas.Width - Gap) / knob.Positions.Count;

        // As large as the longest position lets it be, the same on every button.
        int longest = 1;
        for (int i = 0; i < knob.Positions.Count; ++i)
        {
            longest = Math.Max(longest, knob.Positions[i].Length);
        }
        float text = Math.Clamp((wide - Gap - 4 * Edge) / (CharacterWidth * longest), 16, ButtonText);

        for (int i = 0; i < knob.Positions.Count; ++i)
        {
            string position = knob.Positions[i];
            float x = Gap + i * wide;
            bool pointed = canvas.Touch(x, y, wide - Gap, high, knob, position);

            // The one it stands in is filled, and off is never green.
            bool stands = knob.Index == i;
            Colour fill = !stands ? pointed ? s_pointed : s_button : i == 0 ? s_off : Style.Good;
            canvas.Rectangle(x, y, wide - Gap, high, fill);
            canvas.Outline(x, y, wide - Gap, high, Edge, pointed ? Style.Text : Style.Dim);
            canvas.Text(x + (wide - Gap) / 2, y + (high - text) / 2, position, text, stands ? s_dark : Style.Dim, TextAlign.Centre);
        }
    }
}
