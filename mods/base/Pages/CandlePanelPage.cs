using Encke.Base.Drive;

namespace Encke.Base.Pages;

/// <summary>
/// The panel the candles are started from: along the top what all four need, from left
/// to right, and what the lever works, then a row for each candle, with the two that are
/// across from each other together, and at the foot the thrust and how long the neon
/// lasts. A tab beside the <see cref="TorchPanelPage"/>.
/// </summary>
internal sealed class CandlePanelPage : IDisplayPage
{
    // A finger wants 2 cm, which is 51 units on a panel 0.2 m high.
    private const float ButtonHeight = 52;
    private const float ButtonText = 24;
    private const float Edge = 3;
    private const float Label = 20;
    private const float Reading = 25;
    private const float Figure = 34;

    // The top's columns.
    private const float Left = 14;
    private const float Top = 10;
    private const float Under = 70;
    private const float DoorsWidth = 112;
    private const float Neon = 142;
    private const float NeonWidth = 96;
    private const float NeonStep = 102;
    private const float StepWidth = 56;
    private const float Field = 460;
    private const float FieldWidth = 92;
    private const float Lever = 568;
    private const float LeverWidth = 135;

    // The candles' rows, and what is in one.
    private const float Rows = 144;
    private const float Row = 56;
    private const float Buttons = 46;
    private const float ButtonWidth = 80;
    private const float ButtonStep = 86;
    private const float Status = 314;
    private const float Bar = 470;
    private const float BarWidth = 110;
    private const float Heat = 600;
    private const float Foot = 376;

    // Each beside the one it pairs with.
    private static readonly int[] s_order = [0, 2, 1, 3];
    private static readonly string[] s_letters = ["A", "B", "C", "D"];

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(Style.Back);
        Shared(canvas, in ship);
        LeverFor(canvas, in ship);
        canvas.Line(Left, Rows - 6, canvas.Width - Left, Rows - 6, 2, Style.Dim);
        for (int row = 0; row < s_order.Length; ++row)
        {
            Candle(canvas, in ship, s_order[row], Rows + row * Row);
        }
        Totals(canvas, in ship);
    }

    // The doors, the neon and the magnets.
    private static void Shared(DisplayCanvas canvas, in ShipInstruments ship)
    {
        double doors = PowerFormat.Read(in ship, CandleNames.DoorsOpen);
        double check = PowerFormat.Read(in ship, CandleNames.FieldChecked);
        if (ship.Knob(CandleNames.Doors) is { } doorsKnob)
        {
            KnobButton.Toggle(canvas, Left, Top, DoorsWidth, ButtonHeight, Edge, ButtonText, doorsKnob, doors >= 1 ? Style.Good : Style.Warning);
        }
        Percent(canvas, Left, doors, "SHUT", "OPEN");
        if (ship.Knob(CandleNames.Field) is { } field)
        {
            KnobButton.Toggle(canvas, Field, Top, FieldWidth, ButtonHeight, Edge, ButtonText, field, check >= 1 ? Style.Good : Style.Warning);
        }
        Percent(canvas, Field, check, "OFF", "GOOD");

        Knob? neon = ship.Knob(CandleNames.Neon);
        for (int i = 0; neon is not null && i < neon.Positions.Count; ++i)
        {
            KnobButton.Draw(canvas, Neon + i * NeonStep, Top, NeonWidth, ButtonHeight, Edge, ButtonText, neon, i, i == 0 ? KnobButton.Off : Style.Good);
        }
        if (neon is { Position: "MANUAL" } && ship.Knob(CandleNames.Flow) is { } flow)
        {
            KnobButton.Step(canvas, Neon, Under - 2, StepWidth, ButtonHeight, Edge, 34, flow, -1, "-");
            canvas.Text(Neon + 116, Under + 8, flow.Position, Figure, Style.Text, TextAlign.Centre);
            KnobButton.Step(canvas, Neon + 176, Under - 2, StepWidth, ButtonHeight, Edge, 34, flow, 1, "+");
            canvas.Text(Neon + 242, Under + 14, "kg/s", Label, Style.Dim);
        }
        else
        {
            canvas.Text(Neon, Under, "NEON", Reading, Style.Dim);
        }
    }

    private static void Percent(DisplayCanvas canvas, float x, double share, string none, string all)
    {
        if (share is > 0 and < 1)
        {
            canvas.Text(x, Under, $"{share * 100:F0}%", Reading, Style.Warning);
        }
        else
        {
            canvas.Text(x, Under, share > 0 ? all : none, Reading, share > 0 ? Style.Good : Style.Dim);
        }
    }

    // Whether the lever works the torch or the candles, one under the other.
    private static void LeverFor(DisplayCanvas canvas, in ShipInstruments ship)
    {
        Knob? lever = ship.Knob(CandleNames.Lever);
        for (int i = 0; lever is not null && i < lever.Positions.Count; ++i)
        {
            KnobButton.Draw(canvas, Lever, Top + i * (ButtonHeight + 6), LeverWidth, ButtonHeight, Edge, ButtonText, lever, i, i == 0 ? KnobButton.Off : Style.Good);
        }
    }

    private static void Candle(DisplayCanvas canvas, in ShipInstruments ship, int candle, float y)
    {
        CandleStage stage = CandleFormat.StageOf(in ship, candle);
        double density = PowerFormat.Read(in ship, CandleNames.Density[candle]);
        double kelvin = PowerFormat.Read(in ship, CandleNames.Kelvin[candle]);
        float text = y + (ButtonHeight - Reading) / 2;

        canvas.Text(Left, y + 7, s_letters[candle], 38, Style.Text);

        // HEAT goes from orange to green once it is hot: LIGHT may follow.
        Knob? knob = ship.Knob(CandleNames.Candle[candle]);
        for (int i = 0; knob is not null && i < knob.Positions.Count; ++i)
        {
            Colour lit = i == 0 ? KnobButton.Off : stage >= CandleStage.Hot ? Style.Good : Style.Warning;
            KnobButton.Draw(canvas, Buttons + i * ButtonStep, y, ButtonWidth, ButtonHeight - 2, Edge, ButtonText, knob, i, lit);
        }
        canvas.Text(Status, text, CandleFormat.NameOf(in ship, candle), Reading, CandleFormat.ColourOf(in ship, candle));

        canvas.Rectangle(Bar, y + 16, BarWidth * (float)Math.Clamp(density, 0, 1), 20, stage == CandleStage.Lit ? Style.Good : Style.Warning);
        canvas.Outline(Bar, y + 16, BarWidth, 20, 2, Style.Dim);

        // The neon keeps it at the first of these, and closes in on that from below.
        double hold = PowerFormat.Read(in ship, CandleNames.HoldKelvin);
        double trip = PowerFormat.Read(in ship, CandleNames.TripKelvin);
        Colour heat = kelvin > (hold + trip) / 2 ? Style.Danger : kelvin > hold + 1 ? Style.Warning : Style.Text;
        canvas.Text(Heat, text, $"{kelvin:F0} K", Reading, heat);
    }

    private static void Totals(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Line(Left, Foot - 6, canvas.Width - Left, Foot - 6, 2, Style.Dim);
        canvas.Text(Left, Foot + 4, "THRUST", Label, Style.Dim);
        canvas.Text(Left, Foot + 30, $"{PowerFormat.Read(in ship, CandleNames.ThrustG):F2} g", Figure, Style.Text);
        canvas.Text(150, Foot + 4, "FULL LEVER", Label, Style.Dim);
        canvas.Text(150, Foot + 30, $"{PowerFormat.Read(in ship, CandleNames.FullG):F2} g", Figure, Style.Text);
        canvas.Text(290, Foot + 4, "NEON", Label, Style.Dim);
        canvas.Text(290, Foot + 30, $"{PowerFormat.Read(in ship, CandleNames.FlowNow):F0} kg/s", Figure, Style.Text);
        canvas.Text(446, Foot + 4, "RESERVE", Label, Style.Dim);
        Lasts(canvas, 446, PowerFormat.Read(in ship, CandleNames.ReserveLasts));
        canvas.Text(580, Foot + 4, "WHOLE TANK", Label, Style.Dim);
        Lasts(canvas, 580, PowerFormat.Read(in ship, CandleNames.TankLasts));
    }

    // In minutes and seconds, since at full they last no longer than that.
    private static void Lasts(DisplayCanvas canvas, float x, double seconds)
    {
        if (seconds <= 0)
        {
            canvas.Text(x, Foot + 30, "-", Figure, Style.Dim);
        }
        else if (seconds < 3600)
        {
            int whole = (int)seconds;
            canvas.Text(x, Foot + 30, $"{whole / 60}:{whole % 60:D2}", Figure, seconds < 60 ? Style.Danger : Style.Warning);
        }
        else
        {
            canvas.Text(x, Foot + 30, $"{seconds / 3600:F1} h", Figure, Style.Text);
        }
    }
}
