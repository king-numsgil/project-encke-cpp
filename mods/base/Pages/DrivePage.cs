using Encke.Base.Drive;

namespace Encke.Base.Pages;

/// <summary>
/// What the engines are doing, at a glance: a dial of the acceleration they
/// give, and bars for the throttle and the three turn rates. The numbers are
/// the <see cref="FlightPage"/>'s.
/// </summary>
internal sealed class DrivePage : IDisplayPage
{
    // The dial's ends, degrees clockwise from straight up: from the lower
    // left, over the top, to the lower right.
    private const float DialFrom = -135;
    private const float DialTo = 135;
    private const float DialRadius = 104;
    private const float DialY = 198;

    // More than anybody flies at for long. Past it the needle stays at the end, and
    // the figure goes on.
    private const int DialG = 6;

    private const float BarsTop = 320;
    private const float BarRow = 34;
    private const float BarHeight = 14;

    // Where the bars start: right of the longest label.
    private const float BarsLeft = 150;

    // A turn this fast, degrees a second, fills its bar.
    private const double FullRate = 20;

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(Style.Back);

        canvas.Text(Style.Margin, Style.Margin / 2, "DRIVE", Style.TitleHeight, Style.Dim);
        // A ship whose torch is not simulated has no such gauge, and it is never out.
        string? whyOut = ship.Gauge(TorchNames.Stage) is null ? null : TorchFormat.StageOf(in ship) switch
        {
            TorchStage.Lit => null,
            TorchStage.Lighting => "LIGHTING",
            _ => TorchFormat.NameOf(TorchFormat.HoldOf(in ship)),
        };
        bool candles = CandleFormat.HaveLever(in ship);
        (string engine, Colour colour) = Engine(ship.Live, candles ? CandleFormat.WhyNone(in ship) : whyOut, candles);
        canvas.Text(canvas.Width - Style.Margin, Style.Margin / 2, engine, Style.TitleHeight, colour, TextAlign.Right);

        // What moves reads the live values, and the figures in the dial the
        // held ones, which change slowly enough to be read.
        Dial(canvas, ship.Live.EngineG, ship.Held.EngineG, colour);

        Bar(canvas, 0, "THR", ship.Live.Throttle, colour);
        Bar(canvas, 1, "PITCH", ship.Live.PitchRate / FullRate, Style.Text);
        Bar(canvas, 2, "YAW", ship.Live.YawRate / FullRate, Style.Text);
        Bar(canvas, 3, "ROLL", ship.Live.RollRate / FullRate, Style.Text);
    }

    /// <summary>Which engine the throttle is asking, and its colour: that of the dome's throttle bar.</summary>
    private static (string Name, Colour Colour) Engine(in ShipReadings ship, string? whyOut, bool candles) => ship.Throttle switch
    {
        > 0 when whyOut is not null => (whyOut, Style.Warning),
        > 0 when candles => ("CANDLES", Style.Good),
        > 0 when ship.Boost => ("BOOST", Style.Warning),
        > 0 => ("TORCH", Style.Good),
        < 0 => ("RCS", Style.Warning),
        _ => ("IDLE", Style.Dim),
    };

    private static void Dial(DisplayCanvas canvas, double live, double held, Colour colour)
    {
        float x = canvas.Width / 2;
        canvas.Arc(x, DialY, DialRadius, DialFrom, DialTo, 4, Style.Dim);

        float needle = DialFrom + (float)Math.Clamp(live / DialG, 0, 1) * (DialTo - DialFrom);
        canvas.Arc(x, DialY, DialRadius - 12, DialFrom, needle, 16, colour);

        for (int g = 0; g <= DialG; ++g)
        {
            // The angle is clockwise from up, so the sine goes across and the
            // cosine up; and y runs down.
            float angle = float.DegreesToRadians(DialFrom + g * (DialTo - DialFrom) / DialG);
            (float across, float up) = MathF.SinCos(angle);
            canvas.Line(x + across * (DialRadius + 4), DialY - up * (DialRadius + 4),
                x + across * (DialRadius + 16), DialY - up * (DialRadius + 16), 4, Style.Dim);
        }

        canvas.Text(x, DialY - 36, $"{held:F2}", Style.FigureHeight, Style.Text, TextAlign.Centre);
        canvas.Text(x, DialY + 30, "g", Style.UnitHeight, Style.Dim, TextAlign.Centre);
    }

    /// <summary>A bar about its middle, to the right for more than zero.</summary>
    /// <param name="canvas">What to draw on.</param>
    /// <param name="row">Which row it is, from the top.</param>
    /// <param name="label">What it shows.</param>
    /// <param name="value">-1 to 1 of the bar's reach; past that it stays full.</param>
    /// <param name="colour">Of the bar.</param>
    private static void Bar(DisplayCanvas canvas, int row, string label, double value, Colour colour)
    {
        float y = BarsTop + row * BarRow;
        float half = (canvas.Width - Style.Margin - BarsLeft) / 2;
        float middle = BarsLeft + half;

        canvas.Text(Style.Margin, y, label, Style.UnitHeight, Style.Dim);
        // Capitals stand a little below the middle of their line.
        float top = y + (Style.UnitHeight - BarHeight) / 2 + 2;
        canvas.Rectangle(middle, top, half * (float)Math.Clamp(value, -1, 1), BarHeight, colour);
        canvas.Outline(BarsLeft, top, 2 * half, BarHeight, 2, Style.Dim);
        canvas.Line(middle, top - 4, middle, top + BarHeight + 4, 2, Style.Dim);
    }
}
