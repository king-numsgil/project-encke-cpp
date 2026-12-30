using Encke.Base.Power;

namespace Encke.Base.Pages;

/// <summary>How the power pages write and colour what the <see cref="PowerSystem"/> says.</summary>
internal static class PowerFormat
{
    /// <summary>Whether a bank feeds a bus.</summary>
    /// <param name="ship">The ship.</param>
    /// <param name="bus">Which, from 0.</param>
    public static bool IsLive(in ShipInstruments ship, int bus) => Read(in ship, PowerNames.BusLimit[bus]) > 0;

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

    /// <summary>What the ship takes less what the torch's tap and other sources give her, in watts: under 0 while they give more.</summary>
    /// <param name="ship">The ship.</param>
    public static double NetDraw(in ShipInstruments ship) => Read(in ship, PowerNames.Draw) - Read(in ship, PowerNames.Given);

    /// <summary>A power in kilowatts, or from one up in megawatts or gigawatts.</summary>
    /// <param name="watts">The power, which may be under 0.</param>
    public static string Watts(double watts) => Math.Abs(watts) switch
    {
        // Or a hair under 0 would be written -0.
        < 500 => "0 kW",
        < 999500 => $"{watts / 1000:F0} kW",
        < 9.995e8 => $"{watts / 1e6:F1} MW",
        _ => $"{watts / 1e9:F2} GW",
    };

    /// <summary>
    /// Writes how long a bus's banks last, or that there is no limit, while the torch's tap or
    /// another source carries it, or that the bus is dead.
    /// </summary>
    /// <param name="canvas">What to draw on.</param>
    /// <param name="x">Where <paramref name="align"/> puts it.</param>
    /// <param name="y">The top of the line.</param>
    /// <param name="ship">The ship.</param>
    /// <param name="bus">Which, from 0.</param>
    /// <param name="height">Of the text.</param>
    /// <param name="align">Which part of the text is at <paramref name="x"/>.</param>
    public static void Lasts(DisplayCanvas canvas, float x, float y, in ShipInstruments ship, int bus, float height, TextAlign align)
    {
        double lasts = Read(in ship, PowerNames.BusLasts[bus]);
        if (!IsLive(in ship, bus))
        {
            canvas.Text(x, y, "DEAD", height, Style.Dim, align);
        }
        else if (lasts <= 0)
        {
            canvas.Text(x, y, "NO LIMIT", height, Style.Good, align);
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
