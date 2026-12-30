using System.Runtime.CompilerServices;

namespace Encke.Base.Pages;

/// <summary>How the ship is moving, in numbers: a label, a value and its unit to a row.</summary>
internal sealed class FlightPage : IDisplayPage
{
    // The column of units is this wide; numbers end just before it.
    private const float UnitColumn = 88;
    private const float NumberGap = 12;

    // A unit is smaller than its number, and lowered to stand on one line
    // with it.
    private const float UnitDrop = 0.8f * (Style.TextHeight - Style.UnitHeight);

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        // Numbers only, so the held readings: they change ten times a second,
        // slowly enough to be read.
        ShipReadings now = ship.Held;

        canvas.Clear(Style.Back);
        float y = Style.Margin / 2;
        canvas.Text(Style.Margin, y, "FLIGHT", Style.TitleHeight, Style.Dim);
        canvas.Text(canvas.Width - Style.Margin, y, now.Assist ? "ASSIST" : "ASSIST OFF", Style.TitleHeight,
            now.Assist ? Style.Good : Style.Warning, TextAlign.Right);
        y += Style.Row + 0.4f * Style.Margin;

        Row(canvas, ref y, "ALT", $"{now.Altitude / 1000:F3}", "km");
        Row(canvas, ref y, "SPD", $"{now.Speed:F2}", "m/s");
        Row(canvas, ref y, "V/S", $"{Signed.Mark(now.VerticalSpeed)}{Math.Abs(now.VerticalSpeed):F2}", "m/s");
        Row(canvas, ref y, "THR", $"{Signed.Mark(now.Throttle)}{Math.Abs(now.Throttle) * 100:F0}", "%");
        Row(canvas, ref y, "ACC", $"{now.EngineG:F3}", "g");
        Row(canvas, ref y, "PITCH", $"{Signed.Mark(now.PitchRate)}{Math.Abs(now.PitchRate):F2}", "deg/s");
        Row(canvas, ref y, "YAW", $"{Signed.Mark(now.YawRate)}{Math.Abs(now.YawRate):F2}", "deg/s");
        Row(canvas, ref y, "ROLL", $"{Signed.Mark(now.RollRate)}{Math.Abs(now.RollRate):F2}", "deg/s");
    }

    // The number comes as an interpolated string's handler, not as a string,
    // and goes on to the canvas as one: no garbage is made.
    private static void Row(DisplayCanvas canvas, ref float y, string label, ref DefaultInterpolatedStringHandler number, string unit)
    {
        float units = canvas.Width - Style.Margin - UnitColumn;
        canvas.Text(Style.Margin, y, label, Style.TextHeight, Style.Dim);
        canvas.Text(units - NumberGap, y, ref number, Style.TextHeight, Style.Text, TextAlign.Right);
        canvas.Text(units, y + UnitDrop, unit, Style.UnitHeight, Style.Dim);
        y += Style.Row;
    }
}
