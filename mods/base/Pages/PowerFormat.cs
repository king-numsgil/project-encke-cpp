using Encke.Base.Power;

namespace Encke.Base.Pages;

/// <summary>How the power pages write and colour what the <see cref="PowerSystem"/> says.</summary>
internal static class PowerFormat
{
    /// <summary>Green from the banks, orange from the cells, grey for nothing.</summary>
    public static Colour ColourOf(Supply supply) => supply switch
    {
        Supply.Banks => Style.Good,
        Supply.Cells => Style.Warning,
        _ => Style.Dim,
    };

    /// <summary>What feeds a bus, in a word.</summary>
    public static string NameOf(Supply supply) => supply switch
    {
        Supply.Banks => "BANKS",
        Supply.Cells => "CELLS",
        _ => "DEAD",
    };

    /// <summary>Why something tripped, in a word or two.</summary>
    public static string NameOf(Trip trip) => trip switch
    {
        Trip.HotLeads => "HOT LEADS",
        Trip.Empty => "EMPTY",
        Trip.Overload => "OVERLOAD",
        _ => "",
    };

    /// <summary>What a gauge reads, or 0 on a ship without it.</summary>
    public static double Read(in ShipInstruments ship, string gauge) => ship.Gauge(gauge)?.Value ?? 0;

    /// <summary>A power in kilowatts, or from one up in megawatts or gigawatts.</summary>
    /// <param name="watts">The power.</param>
    public static string Watts(double watts) =>
        watts < 999500 ? $"{watts / 1000:F0} kW" : watts < 9.995e8 ? $"{watts / 1e6:F1} MW" : $"{watts / 1e9:F2} GW";

    /// <summary>Writes how long the banks last, or that the torch's tap, or another source, carries the ship.</summary>
    /// <param name="canvas">What to draw on.</param>
    /// <param name="x">Where <paramref name="align"/> puts it.</param>
    /// <param name="y">The top of the line.</param>
    /// <param name="ship">The ship.</param>
    /// <param name="height">Of the text.</param>
    /// <param name="align">Which part of the text is at <paramref name="x"/>.</param>
    public static void Lasts(DisplayCanvas canvas, float x, float y, in ShipInstruments ship, float height, TextAlign align)
    {
        double lasts = Read(in ship, PowerNames.Lasts);
        if (lasts <= 0 && Read(in ship, PowerNames.Given) > 0)
        {
            canvas.Text(x, y, "ON TAP", height, Style.Good, align);
        }
        else
        {
            Time(canvas, x, y, lasts, height, align);
        }
    }

    /// <summary>Writes a time in hours, or in minutes under one.</summary>
    /// <param name="canvas">What to draw on.</param>
    /// <param name="x">Where <paramref name="align"/> puts it.</param>
    /// <param name="y">The top of the line.</param>
    /// <param name="seconds">The time.</param>
    /// <param name="height">Of the text.</param>
    /// <param name="align">Which part of the text is at <paramref name="x"/>.</param>
    public static void Time(DisplayCanvas canvas, float x, float y, double seconds, float height, TextAlign align)
    {
        double hours = seconds / 3600;
        if (hours < 1)
        {
            canvas.Text(x, y, $"{seconds / 60:F0} min", height, Style.Warning, align);
        }
        else
        {
            canvas.Text(x, y, $"{hours:F1} h", height, Style.Text, align);
        }
    }
}
