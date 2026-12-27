namespace Encke.Base.Pages;

/// <summary>
/// A panel of switches: a row for each of the panel's knobs, with a
/// button for each position it has. Which knobs those are is in the ship's file,
/// so this one page is on every such panel.
/// </summary>
internal sealed class SwitchesPage : IDisplayPage
{
    private const float Gap = 16;
    private const float LabelHeight = 62;
    private const float ButtonText = 62;

    // An armrest's panel is a ninth the size of a display, so its lines are thick.
    private const float Edge = 8;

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
        float text = Math.Clamp(KnobButton.TextFor(longest, wide - Gap - 4 * Edge), 16, ButtonText);

        for (int i = 0; i < knob.Positions.Count; ++i)
        {
            KnobButton.Draw(canvas, Gap + i * wide, y, wide - Gap, high, Edge, text, knob, i, i == 0 ? KnobButton.Off : Style.Good);
        }
    }
}
