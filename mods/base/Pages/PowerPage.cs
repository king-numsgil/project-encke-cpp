using Encke.Base.Power;

namespace Encke.Base.Pages;

/// <summary>
/// What the ship has left and what takes it: a bar for each bank, then what they have
/// to spare over lighting the torch, the draw less what the tap gives, and how long each bus
/// has. The switches are on the pilot's left
/// control panel (<see cref="PowerPanelPage"/>).
/// </summary>
internal sealed class PowerPage : IDisplayPage
{
    private const float BarsTop = 78;
    private const float BarRow = 42;
    private const float BarHeight = 22;

    // Five rows, a little closer than on the other pages.
    private const float RowsTop = 244;
    private const float RowStep = 43;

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

        // Each bus, green while a bank feeds it.
        float right = canvas.Width - Style.Margin;
        canvas.Text(right - 60, Style.Margin / 2, "A", Style.TitleHeight, PowerFormat.IsLive(in ship, 0) ? Style.Good : Style.Dim, TextAlign.Right);
        canvas.Text(right, Style.Margin / 2, "B", Style.TitleHeight, PowerFormat.IsLive(in ship, 1) ? Style.Good : Style.Dim, TextAlign.Right);

        for (int i = 0; i < PowerNames.Banks; ++i)
        {
            Bank(canvas, in ship, i, BarsTop + i * BarRow);
        }

        Row(canvas, 0, "SPARE");
        canvas.Text(right, RowsTop, $"{PowerFormat.Read(in ship, PowerNames.Usable) / 1e9:F1} GJ", Style.TextHeight, Style.Text, TextAlign.Right);
        Row(canvas, 1, "DRAW");
        canvas.Text(right, RowsTop + RowStep, PowerFormat.Watts(PowerFormat.NetDraw(in ship)), Style.TextHeight, Style.Text, TextAlign.Right);
        Row(canvas, 2, "BUS A");
        PowerFormat.Lasts(canvas, right, RowsTop + 2 * RowStep, in ship, 0, Style.TextHeight, TextAlign.Right);
        Row(canvas, 3, "BUS B");
        PowerFormat.Lasts(canvas, right, RowsTop + 3 * RowStep, in ship, 1, Style.TextHeight, TextAlign.Right);
        Row(canvas, 4, "BATTERY");
        canvas.Text(right, RowsTop + 4 * RowStep,$"{PowerFormat.Read(in ship, PowerNames.CellsCharge) * 100:F0}%", Style.TextHeight, Style.Text, TextAlign.Right);
    }

    private static void Row(DisplayCanvas canvas, int row, string label) =>
        canvas.Text(Style.Margin, RowsTop + row * RowStep, label, Style.TextHeight, Style.Dim);

    private static void Bank(DisplayCanvas canvas, in ShipInstruments ship, int bank, float y)
    {
        Knob? knob = ship.Knob(PowerNames.Bank[bank]);
        bool on = knob is { Position: PowerNames.BusA or PowerNames.BusB };
        double full = PowerFormat.Read(in ship, PowerNames.BankCharge[bank]) / Math.Max(1, PowerFormat.Read(in ship, PowerNames.BankCapacity));
        var trip = (Trip)PowerFormat.Read(in ship, PowerNames.BankTrip[bank]);

        float left = Style.Margin + 34;
        float across = canvas.Width - Style.Margin - 90 - left;
        canvas.Text(Style.Margin, y - 4, $"{bank + 1}", 30, Style.Text);
        canvas.Rectangle(left, y, across * (float)Math.Clamp(full, 0, 1), BarHeight, on ? Style.Good : Style.Dim);
        canvas.Outline(left, y, across, BarHeight, 2, Style.Dim);
        canvas.Text(canvas.Width - Style.Margin, y - 2, trip != Trip.None ? "TRIP" : knob?.Position ?? "OFF", Style.UnitHeight,
            trip != Trip.None ? Style.Warning : on ? Style.Good : Style.Dim, TextAlign.Right);
    }
}
