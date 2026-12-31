using System.Runtime.CompilerServices;
using Encke.Base.Drive;

namespace Encke.Base.Pages;

/// <summary>
/// How the ship moves and what makes her: her altitude and speeds, a dial of the
/// acceleration that the engines give, with which of them it is, and bars for the throttle
/// and the three turn rates, each with its number.
/// </summary>
internal sealed class FlightPage : IDisplayPage
{
    // Where things go, on a display wide enough to have the dial beside all the rest, and
    // on one where it is beside the speeds alone, with the bars under both.
    private readonly record struct Layout(
        float RowsTop, float Row, float Text, float Numbers, float DialX, float DialY, float DialRadius, float Figure,
        float BarsTop, float BarRow, float BarsEnd);

    private static readonly Layout s_wide = new(80, 48, Style.TextHeight, 390, 590, 262, 128, Style.FigureHeight, 280, 44, 430);

    // A page this wide or wider has room for the first.
    private const float Wide = 640;

    // The dial's ends, degrees clockwise from straight up: from the lower left, over the
    // top, to the lower right.
    private const float DialFrom = -135;
    private const float DialTo = 135;

    // More than anybody flies at for long. Past it the needle stays at the end, and the
    // figure goes on.
    private const int DialG = 6;

    // Where the bars start, right of the longest label, and what is kept after them for a
    // number and its unit.
    private const float BarsLeft = 118;
    private const float BarNumber = 164;
    private const float BarUnit = 62;
    private const float BarHeight = 14;
    private const float BarText = 28;
    private const float BarUnitText = 22;

    // A turn this fast, degrees a second, fills its bar.
    private const double FullRate = 20;

    // From here on a speed is in kilometres a second, as on the dome.
    private const double FarSpeed = 10000;

    // From here on an altitude has no metres.
    private const double FarAltitude = 1e7;

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        // The held readings for numbers: they change ten times a second, slowly enough to
        // be read. What moves goes by the live ones.
        ShipReadings now = ship.Held;
        ShipReadings live = ship.Live;
        Layout at = canvas.Width >= Wide
            ? s_wide
            : new(68, 42, 34, 262, canvas.Width - 98, 142, 60, 32, 250, 50, canvas.Width - Style.Margin);

        canvas.Clear(Style.Back);
        canvas.Text(Style.Margin, Style.Margin / 2, "FLIGHT", Style.TitleHeight, Style.Dim);
        (string engine, Colour colour) = Engine(in ship);
        canvas.Text(canvas.Width - Style.Margin, Style.Margin / 2, engine, Style.TitleHeight, colour, TextAlign.Right);

        float y = at.RowsTop;
        if (now.Altitude < FarAltitude)
        {
            Row(canvas, in at, ref y, "ALT", $"{now.Altitude / 1000:F3}", "km");
        }
        else
        {
            Row(canvas, in at, ref y, "ALT", $"{now.Altitude / 1000:F0}", "km");
        }
        if (now.Speed < FarSpeed)
        {
            Row(canvas, in at, ref y, "SPD", $"{now.Speed:F2}", "m/s");
        }
        else
        {
            Row(canvas, in at, ref y, "SPD", $"{now.Speed / 1000:F3}", "km/s");
        }
        Row(canvas, in at, ref y, "V/S", $"{Signed.Mark(now.VerticalSpeed)}{Math.Abs(now.VerticalSpeed):F2}", "m/s");
        canvas.Text(Style.Margin, y, now.Assist ? "ASSIST" : "ASSIST OFF", at.Text, now.Assist ? Style.Good : Style.Warning);

        Dial(canvas, in at, live.EngineG, now.EngineG, colour);

        Bar(canvas, in at, 0, "THR", live.Throttle, $"{Signed.Mark(now.Throttle)}{Math.Abs(now.Throttle) * 100:F0}", "%", colour);
        Bar(canvas, in at, 1, "PITCH", live.PitchRate / FullRate, $"{Signed.Mark(now.PitchRate)}{Math.Abs(now.PitchRate):F2}", "deg/s", Style.Text);
        Bar(canvas, in at, 2, "YAW", live.YawRate / FullRate, $"{Signed.Mark(now.YawRate)}{Math.Abs(now.YawRate):F2}", "deg/s", Style.Text);
        Bar(canvas, in at, 3, "ROLL", live.RollRate / FullRate, $"{Signed.Mark(now.RollRate)}{Math.Abs(now.RollRate):F2}", "deg/s", Style.Text);
    }

    // Which engine the throttle is asking, or what keeps it from answering, and its colour:
    // that of the dome's throttle bar.
    private static (string Name, Colour Colour) Engine(in ShipInstruments ship)
    {
        bool candles = CandleFormat.HaveLever(in ship);
        // A ship whose torch is not simulated has no such gauge, and it is never out.
        string? whyOut = candles ? CandleFormat.WhyNone(in ship)
            : ship.Gauge(TorchNames.Stage) is null ? null
            : TorchFormat.StageOf(in ship) switch
            {
                TorchStage.Lit => null,
                TorchStage.Lighting => "LIGHTING",
                _ => TorchFormat.NameOf(TorchFormat.HoldOf(in ship)),
            };
        return ship.Live.Throttle switch
        {
            > 0 when whyOut is not null => (whyOut, Style.Warning),
            > 0 when candles => ("CANDLES", Style.Good),
            > 0 when ship.Live.Boost => ("BOOST", Style.Warning),
            > 0 => ("TORCH", Style.Good),
            < 0 => ("RCS", Style.Warning),
            _ => ("IDLE", Style.Dim),
        };
    }

    // The number comes as an interpolated string's handler, not as a string, and goes on to
    // the canvas as one: no garbage is made.
    private static void Row(DisplayCanvas canvas, in Layout at, ref float y, string label, ref DefaultInterpolatedStringHandler number, string unit)
    {
        canvas.Text(Style.Margin, y, label, at.Text, Style.Dim);
        canvas.Text(at.Numbers - 24, y, ref number, at.Text, Style.Text, TextAlign.Right);
        // Smaller than its number, and lowered to stand on one line with it.
        canvas.Text(at.Numbers - 14, y + 0.8f * (at.Text - Style.UnitHeight), unit, Style.UnitHeight, Style.Dim);
        y += at.Row;
    }

    private static void Dial(DisplayCanvas canvas, in Layout at, double live, double held, Colour colour)
    {
        float line = at.DialRadius / 8;
        canvas.Arc(at.DialX, at.DialY, at.DialRadius, DialFrom, DialTo, 4, Style.Dim);
        float needle = DialFrom + (float)Math.Clamp(live / DialG, 0, 1) * (DialTo - DialFrom);
        canvas.Arc(at.DialX, at.DialY, at.DialRadius - 4 - line / 2, DialFrom, needle, line, colour);

        for (int g = 0; g <= DialG; ++g)
        {
            // The angle is clockwise from up, so the sine goes across and the cosine up; and
            // y runs down.
            (float across, float up) = MathF.SinCos(float.DegreesToRadians(DialFrom + g * (DialTo - DialFrom) / DialG));
            float from = at.DialRadius + 4;
            float to = from + line;
            canvas.Line(at.DialX + across * from, at.DialY - up * from, at.DialX + across * to, at.DialY - up * to, 4, Style.Dim);
        }

        canvas.Text(at.DialX, at.DialY - 0.55f * at.Figure, $"{held:F2}", at.Figure, Style.Text, TextAlign.Centre);
        canvas.Text(at.DialX, at.DialY + 0.45f * at.Figure, "g", Style.UnitHeight, Style.Dim, TextAlign.Centre);
    }

    // A bar about its middle, to the right for more than zero: -1 to 1 of its reach, and past
    // that it stays full.
    private static void Bar(DisplayCanvas canvas, in Layout at, int row, string label, double value, ref DefaultInterpolatedStringHandler number, string unit, Colour colour)
    {
        float y = at.BarsTop + row * at.BarRow;
        float half = (at.BarsEnd - BarNumber - BarsLeft) / 2;
        float middle = BarsLeft + half;

        canvas.Text(Style.Margin, y, label, BarText, Style.Dim);
        // Capitals stand a little below the middle of their line.
        float top = y + (BarText - BarHeight) / 2 + 2;
        canvas.Rectangle(middle, top, half * (float)Math.Clamp(value, -1, 1), BarHeight, colour);
        canvas.Outline(BarsLeft, top, 2 * half, BarHeight, 2, Style.Dim);
        canvas.Line(middle, top - 4, middle, top + BarHeight + 4, 2, Style.Dim);

        canvas.Text(at.BarsEnd - BarUnit, y, ref number, BarText, Style.Text, TextAlign.Right);
        canvas.Text(at.BarsEnd - BarUnit + 6, y + 0.8f * (BarText - BarUnitText), unit, BarUnitText, Style.Dim);
    }
}
