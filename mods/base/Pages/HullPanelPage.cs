namespace Encke.Base.Pages;

/// <summary>
/// The panel for what moves on the outside of the hull: a row for the legs and one for the
/// tail fins, each with its buttons and how far out it is. For the same panel as
/// <see cref="PowerPanelPage"/>.
/// </summary>
internal sealed class HullPanelPage : IDisplayPage
{
    private const float Left = 14;
    private const float Top = 34;
    private const float Row = 110;
    private const float Label = 20;
    private const float Name = 38;
    private const float Buttons = 150;
    private const float ButtonWidth = 130;
    private const float ButtonStep = 138;
    private const float ButtonHeight = 60;
    private const float ButtonText = 26;
    private const float Edge = 3;
    private const float Bar = 450;
    private const float BarWidth = 150;

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(Style.Back);
        canvas.Text(Left, 6, "HULL", Label, Style.Dim);
        // The actuators run off the avionics' supply, by the ship's file.
        bool powered = PowerFormat.Read(in ship, Power.PowerNames.AvionicsLive) > 0;
        Part(canvas, in ship, Top, "legs", "legs_out", powered);
        Part(canvas, in ship, Top + Row, "fins", "fins_out", powered);
        if (!powered)
        {
            canvas.Text(Left, Top + 2 * Row, "NO AVIONICS, NOTHING MOVES", 25, Style.Warning);
        }
    }

    private static void Part(DisplayCanvas canvas, in ShipInstruments ship, float top, string name, string gauge, bool powered)
    {
        if (ship.Knob(name) is not { } knob)
        {
            return;
        }
        double at = PowerFormat.Read(in ship, gauge);
        bool there = at == (knob.IsOn ? 1 : 0);
        Colour colour = there ? Style.Good : Style.Warning;
        float middle = top + ButtonHeight / 2;
        canvas.Text(Left, middle - Name / 2, knob.Label, Name, Style.Text);
        for (int i = 0; i < knob.Positions.Count; ++i)
        {
            KnobButton.Draw(canvas, Buttons + i * ButtonStep, top, ButtonWidth, ButtonHeight, Edge, ButtonText, knob, i, there && i == 0 ? KnobButton.Off : colour);
        }
        canvas.Rectangle(Bar, middle - 11, BarWidth * (float)Math.Clamp(at, 0, 1), 22, colour);
        canvas.Outline(Bar, middle - 11, BarWidth, 22, 2, Style.Dim);
        canvas.Text(Bar + BarWidth + 10, middle - 12, there ? knob.Position : powered ? "MOVING" : "STOPPED", 24, there ? Style.Text : Style.Warning);
    }
}
