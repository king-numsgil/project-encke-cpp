using Encke.Base.Drive;
using Encke.Base.Power;

namespace Encke.Base.Pages;

/// <summary>
/// The panel the torch is started from and set by. Its start is a row of five switches,
/// from left to right, joined by a line that lights as far as things are ready; under
/// that what it waits for, the neon, and the tanks. For the same panel as
/// <see cref="PowerPanelPage"/>, on the pilot's other side, with a tab for the
/// <see cref="CandlePanelPage"/>.
/// </summary>
internal sealed class TorchPanelPage : IDisplayPage
{
    // A finger wants 2 cm, which is 51 units on a panel 0.2 m high.
    private const float ButtonHeight = 52;
    private const float ButtonText = 24;
    private const float Edge = 3;
    private const float Label = 20;
    private const float Reading = 25;
    private const float Figure = 34;
    private const float Line = 5;

    // The start's five columns.
    private const float Left = 14;
    private const float Start = 14;
    private const float StartWidth = 122;
    private const float StartStep = 141.5f;

    private const float Guard = 112;
    private const float Doping = 186;
    private const float DopingWidth = 96;
    private const float DopingStep = 102;
    private const float Steps = 334;
    private const float StepWidth = 56;

    // The last column of the lower half.
    private const float Right = 566;

    private const float Tanks = 286;
    private const float TankRow = 36;
    private const float TankBar = 116;
    private const float TankWidth = 420;
    private const float Foot = 372;

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(Style.Back);
        Sequence(canvas, in ship);
        Status(canvas, in ship);
        Neon(canvas, in ship);
        Tank(canvas, in ship, 0, "NEON", TorchNames.Neon, TorchNames.NeonFull, TorchNames.NeonReserve);
        Tank(canvas, in ship, 1, "PELLETS", TorchNames.Pellets, TorchNames.PelletsFull, null);
        Totals(canvas, in ship);
    }

    private static void Sequence(DisplayCanvas canvas, in ShipInstruments ship)
    {
        TorchStage stage = TorchFormat.StageOf(in ship);
        bool lit = stage == TorchStage.Lit;
        double field = PowerFormat.Read(in ship, TorchNames.FieldUp);
        double warm = PowerFormat.Read(in ship, TorchNames.DriversWarm);
        double tap = PowerFormat.Read(in ship, PowerNames.TorchTap);
        bool pellets = PowerFormat.Read(in ship, TorchNames.Pellets) > 0;
        bool feeds = pellets && ship.Knob(TorchNames.Feed) is { IsOn: true };
        bool armed = ship.Knob(TorchNames.Ignite) is { IsOn: true };

        // Green as far as each and all before it are ready.
        bool ready = field >= 1;
        Switch(canvas, in ship, 0, TorchNames.Field, ready, ready);
        ready &= feeds;
        Switch(canvas, in ship, 1, TorchNames.Feed, feeds, ready);
        ready &= warm >= 1;
        Switch(canvas, in ship, 2, TorchNames.Drivers, warm >= 1, ready);
        ready &= armed;
        Switch(canvas, in ship, 3, TorchNames.Ignite, true, ready && lit);
        Switch(canvas, in ship, 4, TorchNames.Tap, tap > 0 || !lit, false);

        const float Under = Start + ButtonHeight + 8;
        Percent(canvas, 0, Under, field, "DOWN", "UP");
        canvas.Text(Column(1), Under, pellets ? feeds ? "READY" : "SHUT" : "EMPTY", Reading, !pellets ? Style.Warning : feeds ? Style.Good : Style.Dim);
        Percent(canvas, 2, Under, warm, "COLD", "WARM");
        if (stage == TorchStage.Out)
        {
            // Each light costs the banks, so what is left of those counts.
            double lights = PowerFormat.Read(in ship, TorchNames.Lights);
            canvas.Text(Column(3), Under, $"{lights:F0} LEFT", Reading, lights > 0 ? Style.Text : Style.Warning);
        }
        else
        {
            canvas.Text(Column(3), Under, lit ? "LIT" : "LIGHTING", Reading, lit ? Style.Good : Style.Warning);
        }
        if (tap > 0)
        {
            canvas.Text(Column(4), Under, $"{tap / 1e6:F0} MW", Reading, Style.Good);
        }
        else
        {
            canvas.Text(Column(4), Under, "0 MW", Reading, lit ? Style.Danger : Style.Dim);
        }
    }

    private static float Column(int column) => Left + column * StartStep;

    // On and not ready is orange. The line to the next is lit once `reached`.
    private static void Switch(DisplayCanvas canvas, in ShipInstruments ship, int column, string name, bool fine, bool reached)
    {
        float x = Column(column);
        if (column < 4)
        {
            canvas.Line(x + StartWidth, Start + ButtonHeight / 2, x + StartStep, Start + ButtonHeight / 2, Line, reached ? Style.Good : Style.Dim);
        }
        if (ship.Knob(name) is { } knob)
        {
            KnobButton.Toggle(canvas, x, Start, StartWidth, ButtonHeight, Edge, ButtonText, knob, fine ? Style.Good : Style.Warning);
        }
    }

    private static void Percent(DisplayCanvas canvas, int column, float y, double share, string none, string all)
    {
        if (share is > 0 and < 1)
        {
            canvas.Text(Column(column), y, $"{share * 100:F0}%", Reading, Style.Warning);
        }
        else
        {
            canvas.Text(Column(column), y, share > 0 ? all : none, Reading, share > 0 ? Style.Good : Style.Dim);
        }
    }

    // The override beside what is missing, which it is there to pass over.
    private static void Status(DisplayCanvas canvas, in ShipInstruments ship)
    {
        if (ship.Knob(TorchNames.Override) is { } guard)
        {
            KnobButton.Guarded(canvas, Left, Guard, StartWidth, ButtonHeight, Edge, 21, guard);
        }
        TorchStage stage = TorchFormat.StageOf(in ship);
        TorchHold hold = TorchFormat.HoldOf(in ship);
        string status = stage switch
        {
            TorchStage.Lit => "BURNING",
            TorchStage.Lighting => "LIGHTING",
            _ => TorchFormat.NameOf(hold),
        };
        Colour colour = hold is TorchHold.Bell or TorchHold.Overheat ? Style.Danger
            : hold != TorchHold.None || stage == TorchStage.Lighting ? Style.Warning
            : Style.Good;
        canvas.Text(Column(1), Guard + 8, status, 40, colour);
        double rate = PowerFormat.Read(in ship, PowerNames.TorchRate);
        canvas.Text(Right, Guard - 4, "PULSES", Label, Style.Dim);
        canvas.Text(Right, Guard + 20, $"{rate:F1} Hz", Figure, Style.Text);
        canvas.Line(Left, Doping - 10, canvas.Width - Left, Doping - 10, 2, Style.Dim);
    }

    private static void Neon(DisplayCanvas canvas, in ShipInstruments ship)
    {
        const float Buttons = Doping + 26;
        Knob? doping = ship.Knob(TorchNames.Doping);
        canvas.Text(Left, Doping, "DOPING", Label, Style.Dim);
        for (int i = 0; doping is not null && i < doping.Positions.Count; ++i)
        {
            KnobButton.Draw(canvas, Left + i * DopingStep, Buttons, DopingWidth, ButtonHeight, Edge, ButtonText, doping, i, i == 0 ? KnobButton.Off : Style.Good);
        }

        // What it takes now, whoever sets it, and by hand the means to.
        canvas.Text(Steps, Doping, "NEON : PELLETS", Label, Style.Dim);
        if (doping is { Position: "MANUAL" } && ship.Knob(TorchNames.DopingRatio) is { } ratio)
        {
            KnobButton.Step(canvas, Steps, Buttons, StepWidth, ButtonHeight, Edge, 34, ratio, -1, "-");
            KnobButton.Step(canvas, Steps + 156, Buttons, StepWidth, ButtonHeight, Edge, 34, ratio, 1, "+");
        }
        double takes = PowerFormat.Read(in ship, TorchNames.Ratio);
        if (takes < 10)
        {
            canvas.Text(Steps + 106, Buttons + 9, $"{takes:F1}", Figure, Style.Text, TextAlign.Centre);
        }
        else
        {
            canvas.Text(Steps + 106, Buttons + 9, $"{takes:F0}", Figure, Style.Text, TextAlign.Centre);
        }
        canvas.Text(Right, Doping, "FULL LEVER", Label, Style.Dim);
        canvas.Text(Right, Buttons + 9, $"{PowerFormat.Read(in ship, TorchNames.FullG):F2} g", Figure, Style.Text);
    }

    // The mark on a bar is what the torch leaves for the candles.
    private static void Tank(DisplayCanvas canvas, in ShipInstruments ship, int row, string label, string gauge, string capacity, string? reserve)
    {
        float y = Tanks + row * TankRow;
        double holds = PowerFormat.Read(in ship, gauge);
        double full = Math.Max(1, PowerFormat.Read(in ship, capacity));
        double keeps = reserve is null ? 0 : PowerFormat.Read(in ship, reserve);
        Colour colour = holds > keeps ? Style.Good : Style.Warning;
        canvas.Text(Left, y + 2, label, Label, Style.Dim);
        canvas.Rectangle(TankBar, y, TankWidth * (float)Math.Clamp(holds / full, 0, 1), 24, colour);
        canvas.Outline(TankBar, y, TankWidth, 24, 2, Style.Dim);
        if (keeps > 0)
        {
            float mark = TankBar + TankWidth * (float)(keeps / full);
            canvas.Line(mark, y - 5, mark, y + 29, 3, Style.Text);
        }
        canvas.Text(Right, y, $"{holds / 1000:F1} t", Reading, holds > keeps ? Style.Text : Style.Warning);
    }

    private static void Totals(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Line(Left, Foot - 6, canvas.Width - Left, Foot - 6, 2, Style.Dim);
        canvas.Text(Left, Foot + 6, "SHIP", Label, Style.Dim);
        canvas.Text(Left, Foot + 32, $"{PowerFormat.Read(in ship, TorchNames.ShipMass) / 1000:F1} t", Figure, Style.Text);

        // At the rate it burns at, or the full lever's.
        canvas.Text(Steps, Foot + 6, TorchFormat.StageOf(in ship) == TorchStage.Lit ? "TANKS LAST" : "TANKS LAST, FULL LEVER", Label, Style.Dim);
        double hours = PowerFormat.Read(in ship, TorchNames.Lasts) / 3600;
        if (hours < 1)
        {
            canvas.Text(Steps, Foot + 32, $"{hours * 60:F0} min", Figure, Style.Warning);
        }
        else if (hours < 48)
        {
            canvas.Text(Steps, Foot + 32, $"{hours:F1} h", Figure, Style.Text);
        }
        else
        {
            canvas.Text(Steps, Foot + 32, $"{hours / 24:F1} d", Figure, Style.Text);
        }
    }
}
