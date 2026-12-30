using Encke.Base.Cooling;
using Encke.Base.Drive;

namespace Encke.Base.Pages;

/// <summary>
/// The panel the cooling is started from: a drawing of the two loops, one over the
/// other, each from its lithium on the left through its pumps to its half of the hull
/// on the right. A line lights once it carries something. For the same panel as
/// <see cref="PowerPanelPage"/>.
/// </summary>
internal sealed class CoolingPanelPage : IDisplayPage
{
    // A finger wants 2 cm, which is 51 units on a panel 0.2 m high.
    private const float ButtonHeight = 52;
    private const float ButtonText = 24;
    private const float Edge = 3;
    private const float Label = 20;
    private const float Reading = 25;
    private const float Line = 5;

    // The columns: the lithium and its heater, the pumps, the hull.
    private const float Left = 14;
    private const float HeaterButtons = 138;
    private const float HeaterWidth = 66;
    private const float HeaterStep = 72;
    private const float InRail = 296;
    private const float PumpButtons = 312;
    private const float PumpWidth = 104;
    private const float OutRail = 520;
    private const float Hull = 552;
    private const float HullWidth = 151;

    // A loop has two rows, for its pumps.
    private const float First = 34;
    private const float Second = 206;
    private const float Row = 64;
    private const float Foot = 372;

    // What a full bar of the hull's stands for, in kelvin.
    private const double HottestShown = 2400;

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(Style.Back);
        canvas.Text(Left, 6, "LITHIUM", Label, Style.Dim);
        canvas.Text(PumpButtons, 6, "PUMPS", Label, Style.Dim);
        canvas.Text(Hull, 6, "HULL", Label, Style.Dim);
        Loop(canvas, in ship, 0, First);
        Loop(canvas, in ship, 1, Second);
        Torch(canvas, in ship);
    }

    private static void Loop(DisplayCanvas canvas, in ShipInstruments ship, int loop, float top)
    {
        bool molten = PowerFormat.Read(in ship, CoolingNames.Molten[loop]) > 0;
        bool flows = PowerFormat.Read(in ship, CoolingNames.Most[loop]) > 0;
        float first = top + ButtonHeight / 2;
        float middle = first + Row / 2;

        // Molten lithium stands ready up to the pumps, and flows past those.
        Colour ready = molten ? Style.Good : Style.Dim;
        canvas.Line(HeaterButtons + 2 * HeaterStep - 8, middle, InRail, middle, Line, ready);
        canvas.Line(InRail, first, InRail, first + Row, Line, ready);
        canvas.Line(OutRail, first, OutRail, first + Row, Line, flows ? Style.Good : Style.Dim);
        canvas.Line(OutRail, middle, Hull, middle, Line, flows ? Style.Good : Style.Dim);

        canvas.Text(Left, middle - 24, $"{loop + 1}", 38, Style.Text);
        canvas.Text(Left + 30, middle - 26, $"{PowerFormat.Read(in ship, CoolingNames.Lithium[loop]):F0} K", Reading, ready == Style.Dim ? Style.Text : ready);
        if (!molten)
        {
            canvas.Text(Left + 30, middle + 4, "FROZEN", Label, Style.Dim);
        }

        // HEAT goes from orange to green as the lithium melts: the pumps may follow.
        if (ship.Knob(CoolingNames.Heater[loop]) is { } heater)
        {
            for (int i = 0; i < heater.Positions.Count; ++i)
            {
                Colour lit = i == 0 ? KnobButton.Off : molten ? Style.Good : Style.Warning;
                KnobButton.Draw(canvas, HeaterButtons + i * HeaterStep, middle - ButtonHeight / 2, HeaterWidth, ButtonHeight, Edge, ButtonText, heater, i, lit);
            }
        }
        for (int i = 0; i < CoolingNames.PumpsPerLoop; ++i)
        {
            Pump(canvas, in ship, loop * CoolingNames.PumpsPerLoop + i, top + i * Row);
        }
        HalfHull(canvas, in ship, loop, middle);
    }

    private static void Pump(DisplayCanvas canvas, in ShipInstruments ship, int pump, float y)
    {
        double draw = PowerFormat.Read(in ship, CoolingNames.PumpDraw[pump]);
        float middle = y + ButtonHeight / 2;
        Colour line = draw > 0 ? Style.Good : Style.Dim;
        canvas.Line(InRail, middle, PumpButtons, middle, Line, line);
        canvas.Line(PumpButtons + PumpWidth, middle, OutRail, middle, Line, line);
        if (ship.Knob(CoolingNames.Pump[pump]) is { } knob)
        {
            // On without power it stands still, and is orange.
            KnobButton.Toggle(canvas, PumpButtons, y, PumpWidth, ButtonHeight, Edge, ButtonText, knob, draw > 0 ? Style.Good : Style.Warning);
        }
        float reading = PumpButtons + PumpWidth + 8;
        if (PowerFormat.Read(in ship, CoolingNames.PumpTrip[pump]) > 0)
        {
            canvas.Text(reading, middle - Label - 6, "FROZEN", Label, Style.Warning);
        }
        else if (draw > 0)
        {
            canvas.Text(reading, middle - Label - 6, $"{draw / 1e6:F1} MW", Label, Style.Text);
        }
    }

    // Green up to what it may be for good, which a mark on the bar shows, and then
    // orange, and red.
    private static void HalfHull(DisplayCanvas canvas, in ShipInstruments ship, int loop, float middle)
    {
        double heat = PowerFormat.Read(in ship, CoolingNames.Hull[loop]);
        double limit = PowerFormat.Read(in ship, CoolingNames.HullLimit);
        Colour colour = heat > PowerFormat.Read(in ship, CoolingNames.HullDanger) ? Style.Danger : heat > limit ? Style.Warning : Style.Good;
        canvas.Text(Hull + 8, middle - 48, $"{heat:F0} K", 36, colour);
        canvas.Rectangle(Hull, middle - 8, HullWidth * (float)Math.Clamp(heat / HottestShown, 0, 1), 16, colour);
        canvas.Outline(Hull, middle - 8, HullWidth, 16, 2, Style.Dim);
        float mark = Hull + HullWidth * (float)(limit / HottestShown);
        canvas.Line(mark, middle - 14, mark, middle + 14, 3, Style.Text);
        canvas.Text(Hull + 8, middle + 18, $"{PowerFormat.Read(in ship, CoolingNames.Carries[loop]) / 1e6:F0} MW", Reading, Style.Text);
        canvas.Text(Hull + 8, middle + 45, "HEAT IN", Label, Style.Dim);
    }

    // The torch's pulses against those the loops keep up with, and the heat it is left
    // with.
    private static void Torch(DisplayCanvas canvas, in ShipInstruments ship)
    {
        double rate = PowerFormat.Read(in ship, TorchNames.Rate);
        double cooled = PowerFormat.Read(in ship, TorchNames.CooledRate);
        double held = PowerFormat.Read(in ship, TorchNames.HeatPort.Held);
        bool tripped = PowerFormat.Read(in ship, TorchNames.HeatPort.Trip) > 0;
        canvas.Line(Left, Foot - 6, canvas.Width - Left, Foot - 6, 2, Style.Dim);
        canvas.Text(Left, Foot + 6, "TORCH RATE", Label, Style.Dim);
        canvas.Text(Left, Foot + 32, $"{rate:F1} Hz", 34, rate > cooled ? Style.Warning : Style.Text);
        canvas.Text(170, Foot + 6, "COOLING LIMIT", Label, Style.Dim);
        canvas.Text(170, Foot + 32, $"{cooled:F1} Hz", 34, Style.Text);

        Colour colour = tripped ? Style.Danger : Style.Warning;
        canvas.Text(338, Foot + 6, tripped ? "TORCH OVERHEATED" : "TORCH HEAT", Label, tripped ? colour : Style.Dim);
        canvas.Rectangle(338, Foot + 38, 200 * (float)Math.Clamp(held, 0, 1), 22, colour);
        canvas.Outline(338, Foot + 38, 200, 22, 2, Style.Dim);

        // As on the power panel: orange around it while there is something to clear.
        if (ship.Knob(CoolingNames.Reset) is { } reset)
        {
            foreach (string gauge in CoolingNames.PumpTrip)
            {
                tripped |= PowerFormat.Read(in ship, gauge) > 0;
            }
            KnobButton.Draw(canvas, Hull + 12, Foot + 8, HullWidth - 12, 60, Edge, 28, reset, 1, Style.Warning);
            if (tripped)
            {
                canvas.Outline(Hull + 12, Foot + 8, HullWidth - 12, 60, 6, Style.Warning);
            }
        }
    }
}
