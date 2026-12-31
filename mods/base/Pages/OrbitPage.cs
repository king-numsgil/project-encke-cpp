namespace Encke.Base.Pages;

/// <summary>
/// The path the ship takes with her engines off: drawn about the planet, seen from over its
/// plane so that she goes round to the left, and in numbers. Altitudes are over the planet's
/// radius.
/// </summary>
internal sealed class OrbitPage : IDisplayPage
{
    // How a path stands with the planet: whether it comes back, and how low.
    private enum Fate
    {
        Stable,
        InAir,
        Impact,
        Escape,
    }

    // A page this wide or wider has the drawing beside the numbers, and not over them.
    private const float Wide = 640;

    // The planet, darker than anything written, so that a low orbit stands out against it.
    private static readonly Colour s_planet = new(16, 38, 46);

    private const float NumbersRow = 38;
    private const float Number = 32;
    private const float Unit = 24;

    // Straight pieces that the path is drawn in.
    private const int Pieces = 120;

    // The least the planet is drawn as, however far the path goes.
    private const float SmallestPlanet = 4;

    // Free around the drawing, for the letters at its ends.
    private const float Around = 22;

    // Under this the lowest and the highest point are a kilometre apart in low orbit, and
    // a breath of the thrusters sends them round the planet.
    private const double Circular = 1e-4;

    // Of an open path, what is drawn goes this many times as far out as the ship is.
    private const double Beyond = 2.5;

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(Style.Back);
        canvas.Text(Style.Margin, Style.Margin / 2, "ORBIT", Style.TitleHeight, Style.Dim);
        ShipReadings now = ship.Held;
        if (now.Orbit is not { } held || ship.Live.Orbit is not { } live)
        {
            canvas.Text(canvas.Width / 2, canvas.Height / 2 - 20, "NO DATA", Style.TextHeight, Style.Dim, TextAlign.Centre);
            return;
        }

        Fate fate = FateOf(in held, in now);
        (string name, Colour colour) = fate switch
        {
            Fate.Escape => ("ESCAPE", Style.Warning),
            Fate.Impact => ("IMPACT", Style.Warning),
            Fate.InAir => ("IN AIR", Style.Warning),
            _ => ("STABLE", Style.Good),
        };
        canvas.Text(canvas.Width - Style.Margin, Style.Margin / 2, name, Style.TitleHeight, colour, TextAlign.Right);

        if (canvas.Width >= Wide)
        {
            float middle = canvas.Width / 2;
            Path(canvas, in live, in ship, Style.Margin, 72, middle - Style.Margin, canvas.Height - 84);
            Numbers(canvas, in held, in now, fate, middle, canvas.Width - Style.Margin, 130);
        }
        else
        {
            Path(canvas, in live, in ship, Style.Margin, 62, canvas.Width - 2 * Style.Margin, 198);
            Numbers(canvas, in held, in now, fate, Style.Margin, canvas.Width - Style.Margin, 264);
        }
    }

    private static Fate FateOf(in Orbit orbit, in ShipReadings ship) =>
        orbit.Periapsis < ship.BodyRadius ? Fate.Impact
        : orbit.Periapsis < ship.BodyRadius + ship.BodyAir ? Fate.InAir
        : orbit.IsClosed ? Fate.Stable
        : Fate.Escape;

    private static void Numbers(DisplayCanvas canvas, in Orbit orbit, in ShipReadings ship, Fate fate, float left, float right, float y)
    {
        bool circular = orbit.Eccentricity < Circular;
        Altitude(canvas, left, right, y, "AP", orbit.Apoapsis - ship.BodyRadius, circular ? double.PositiveInfinity : orbit.TimeToApoapsis, Style.Text);
        y += NumbersRow;
        Altitude(canvas, left, right, y, "PE", orbit.Periapsis - ship.BodyRadius, circular ? double.PositiveInfinity : orbit.TimeToPeriapsis,
            fate is Fate.Impact or Fate.InAir ? Style.Warning : Style.Text);
        y += NumbersRow;
        canvas.Text(left, y, "PERIOD", Number, Style.Dim);
        Time(canvas, right, y, orbit.Period, Style.Text);
        y += NumbersRow;
        canvas.Text(left, y, "INCL", Number, Style.Dim);
        canvas.Text(right - 50, y, $"{orbit.Inclination:F2}", Number, Style.Text, TextAlign.Right);
        canvas.Text(right, y + 0.8f * (Number - Unit), "deg", Unit, Style.Dim, TextAlign.Right);
        y += NumbersRow;
        canvas.Text(left, y, "ECC", Number, Style.Dim);
        canvas.Text(right, y, $"{orbit.Eccentricity:F4}", Number, Style.Text, TextAlign.Right);
    }

    // One of the ends: how high it is, and how long until she is there.
    private static void Altitude(DisplayCanvas canvas, float left, float right, float y, string label, double metres, double seconds, Colour colour)
    {
        canvas.Text(left, y, label, Number, Style.Dim);
        float units = left + 170;
        if (!double.IsFinite(metres))
        {
            canvas.Text(units, y, "--", Number, Style.Dim, TextAlign.Right);
        }
        else
        {
            // Two calls, since which format it is has to be written in the string.
            if (Math.Abs(metres) < 1e7)
            {
                canvas.Text(units, y, $"{metres / 1000:F1}", Number, colour, TextAlign.Right);
            }
            else
            {
                canvas.Text(units, y, $"{metres / 1000:F0}", Number, colour, TextAlign.Right);
            }
            canvas.Text(units + 8, y + 0.8f * (Number - Unit), "km", Unit, Style.Dim);
        }
        Time(canvas, right, y, seconds, Style.Text);
    }

    // Hours, minutes and seconds, or days once there are many.
    private static void Time(DisplayCanvas canvas, float right, float y, double seconds, Colour colour)
    {
        if (!double.IsFinite(seconds))
        {
            canvas.Text(right, y, "--", Number, Style.Dim, TextAlign.Right);
        }
        else if (seconds >= 100 * 3600)
        {
            canvas.Text(right, y, $"{seconds / 86400:F1} d", Number, colour, TextAlign.Right);
        }
        else
        {
            int whole = (int)seconds;
            canvas.Text(right, y, $"{whole / 3600}:{whole / 60 % 60:D2}:{whole % 60:D2}", Number, colour, TextAlign.Right);
        }
    }

    // The planet, the path and the ship, as large as they go in the box. The ascending node
    // is to the right, where it stays however the ends wander.
    private static void Path(DisplayCanvas canvas, in Orbit orbit, in ShipInstruments ship, float left, float top, float width, float height)
    {
        double radius = ship.Live.BodyRadius;
        double air = radius + ship.Live.BodyAir;
        double here = orbit.DistanceAt(orbit.Angle);
        double farthest = orbit.IsClosed ? double.PositiveInfinity : Math.Max(Beyond * here, 2 * radius);

        // What there is to fit in: the planet all round, and the path.
        double west = -radius, east = radius, south = -radius, north = radius;
        for (int i = 0; i < Pieces; ++i)
        {
            if (At(in orbit, i, farthest) is { } point)
            {
                west = Math.Min(west, point.X);
                east = Math.Max(east, point.X);
                south = Math.Min(south, point.Y);
                north = Math.Max(north, point.Y);
            }
        }
        double scale = Math.Min((width - 2 * Around) / (east - west), (height - 2 * Around) / (north - south));
        float x = left + width / 2 - (float)((west + east) / 2 * scale);
        float y = top + height / 2 + (float)((south + north) / 2 * scale);

        Disc(canvas, x, y, Math.Max(SmallestPlanet, (float)(radius * scale)), s_planet);

        (double X, double Y)? last = At(in orbit, 0, farthest);
        for (int i = 1; i <= Pieces; ++i)
        {
            (double X, double Y)? next = At(in orbit, i, farthest);
            if (last is { } a && next is { } b)
            {
                bool low = Math.Min(Math.Sqrt(a.X * a.X + a.Y * a.Y), Math.Sqrt(b.X * b.X + b.Y * b.Y)) < air;
                canvas.Line(x + (float)(a.X * scale), y - (float)(a.Y * scale), x + (float)(b.X * scale), y - (float)(b.Y * scale), 3,
                    low ? Style.Warning : Style.Good);
            }
            last = next;
        }

        if (orbit.Eccentricity >= Circular)
        {
            End(canvas, "P", orbit.PeriapsisAngle, orbit.Periapsis, x, y, scale);
            if (orbit.IsClosed)
            {
                End(canvas, "A", orbit.PeriapsisAngle + 180, orbit.Apoapsis, x, y, scale);
            }
        }

        (double sin, double cos) = Math.SinCos(orbit.Angle * (Math.PI / 180));
        Disc(canvas, x + (float)(cos * here * scale), y - (float)(sin * here * scale), 8, Style.Text);
    }

    // A ring as thick as it is wide. Where one starts and ends is a gap as fine as a hair,
    // so a second one, begun on the other side, covers it.
    private static void Disc(DisplayCanvas canvas, float x, float y, float radius, Colour colour)
    {
        canvas.Arc(x, y, radius / 2, 0, 360, radius, colour);
        canvas.Arc(x, y, radius / 2, 180, 540, radius, colour);
    }

    // A point of the path in its plane, or null where it is too far out to draw.
    private static (double X, double Y)? At(in Orbit orbit, int piece, double farthest)
    {
        // From the lowest point, so that the pieces meet it whichever way it lies.
        double angle = orbit.PeriapsisAngle + 360.0 * piece / Pieces;
        double distance = orbit.DistanceAt(angle);
        if (!double.IsFinite(distance) || distance > farthest)
        {
            return null;
        }
        (double sin, double cos) = Math.SinCos(angle * (Math.PI / 180));
        return (cos * distance, sin * distance);
    }

    // The letter of an end, out from it.
    private static void End(DisplayCanvas canvas, string letter, double angle, double distance, float x, float y, double scale)
    {
        (double sin, double cos) = Math.SinCos(angle * (Math.PI / 180));
        float out_ = (float)(distance * scale) + 14;
        canvas.Text(x + (float)cos * out_, y - (float)sin * out_ - 11, letter, 22, Style.Dim, TextAlign.Centre);
    }
}
