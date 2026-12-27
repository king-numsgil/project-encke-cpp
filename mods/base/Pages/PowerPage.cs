using Encke.Base.Power;

namespace Encke.Base.Pages;

/// <summary>
/// What the ship has left and what takes it: a bar for each bank, then what is
/// usable, the draw, and how long that lasts. The switches are on the pilot's left
/// control panel (<see cref="PowerPanelPage"/>).
/// </summary>
internal sealed class PowerPage : IDisplayPage
{
    private const float BarsTop = 78;
    private const float BarRow = 42;
    private const float BarHeight = 22;
    private const float RowsTop = 256;

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(Style.Back);
        canvas.Text(Style.Margin, Style.Margin / 2, "POWER", Style.TitleHeight, Style.Dim);
        if (ship.Gauge(PowerNames.Usable) is null)
        {
            canvas.Text(canvas.Width / 2, canvas.Height / 2 - 20, "NO DATA", Style.TextHeight, Style.Dim, TextAlign.Centre);
            return;
        }

        // Each bus in the colour of what feeds it.
        float right = canvas.Width - Style.Margin;
        canvas.Text(right - 60, Style.Margin / 2, "A", Style.TitleHeight, PowerFormat.ColourOf((Supply)PowerFormat.Read(in ship, PowerNames.BusSupply[0])), TextAlign.Right);
        canvas.Text(right, Style.Margin / 2, "B", Style.TitleHeight, PowerFormat.ColourOf((Supply)PowerFormat.Read(in ship, PowerNames.BusSupply[1])), TextAlign.Right);

        for (int i = 0; i < PowerNames.Banks; ++i)
        {
            Bank(canvas, in ship, i, BarsTop + i * BarRow);
        }

        Row(canvas, 0, "USABLE");
        canvas.Text(right, RowsTop, $"{PowerFormat.Read(in ship, PowerNames.Usable) / 1e9:F1} GJ", Style.TextHeight, Style.Text, TextAlign.Right);
        Row(canvas, 1, "DRAW");
        canvas.Text(right, RowsTop + Style.Row, PowerFormat.Watts(PowerFormat.Read(in ship, PowerNames.Draw)), Style.TextHeight, Style.Text, TextAlign.Right);
        Row(canvas, 2, "LASTS");
        PowerFormat.Time(canvas, right, RowsTop + 2 * Style.Row, PowerFormat.Read(in ship, PowerNames.Lasts), Style.TextHeight, TextAlign.Right);
        Row(canvas, 3, "CELLS");
        canvas.Text(right, RowsTop + 3 * Style.Row, $"{PowerFormat.Read(in ship, PowerNames.CellsCharge) * 100:F0}%", Style.TextHeight, Style.Text, TextAlign.Right);
    }

    private static void Row(DisplayCanvas canvas, int row, string label) =>
        canvas.Text(Style.Margin, RowsTop + row * Style.Row, label, Style.TextHeight, Style.Dim);

    private static void Bank(DisplayCanvas canvas, in ShipInstruments ship, int bank, float y)
    {
        bool on = ship.Knob(PowerNames.Bank[bank]) is { Position: "ON" };
        double full = PowerFormat.Read(in ship, PowerNames.BankCharge[bank]) / Math.Max(1, PowerFormat.Read(in ship, PowerNames.BankCapacity));
        var trip = (Trip)PowerFormat.Read(in ship, PowerNames.BankTrip[bank]);

        float left = Style.Margin + 34;
        float across = canvas.Width - Style.Margin - 90 - left;
        canvas.Text(Style.Margin, y - 4, $"{bank + 1}", 30, Style.Text);
        canvas.Rectangle(left, y, across * (float)Math.Clamp(full, 0, 1), BarHeight, on ? Style.Good : Style.Dim);
        canvas.Outline(left, y, across, BarHeight, 2, Style.Dim);
        canvas.Text(canvas.Width - Style.Margin, y - 2, trip != Trip.None ? "TRIP" : on ? "ON" : "OFF", Style.UnitHeight,
            trip != Trip.None ? Style.Warning : on ? Style.Good : Style.Dim, TextAlign.Right);
    }
}
