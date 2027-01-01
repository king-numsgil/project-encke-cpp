namespace Encke.Base.Pages;

/// <summary>
/// The path the ship takes with her engines off: drawn about the planet, seen from over its
/// plane so that she goes round to the left, and in numbers. Altitudes are over the planet's
/// radius. If it goes into the Moon's sphere of influence, or out of the one she is in, the
/// page says when, and how low she then comes over the body that pulls on her from there.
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

    // A moon is drawn once the path goes this much of the way out to it.
    private const double Toward = 0.5;

    // Where she next crosses into another sphere, found once for each readings that are held:
    // ten times a second, however many displays show the page.
    private ShipReadings _readings;
    private Encounter? _encounter;

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(Style.Back);
        ShipReadings now = ship.Held;
        canvas.Text(Style.Margin, Style.Margin / 2, now.Body is { } about ? $"{about.Name.ToUpperInvariant()} ORBIT" : "ORBIT",
            Style.TitleHeight, Style.Dim);
        if (now.Orbit is not { } held || ship.Live.Orbit is not { } live)
        {
            canvas.Text(canvas.Width / 2, canvas.Height / 2 - 20, "NO DATA", Style.TextHeight, Style.Dim, TextAlign.Centre);
            return;
        }

        if (now != _readings)
        {
            _readings = now;
            _encounter = now.FindEncounter();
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
            Path(canvas, in live, in ship, _encounter, Style.Margin, 72, middle - Style.Margin, canvas.Height - 84);
            Numbers(canvas, in held, in now, _encounter, fate, middle, canvas.Width - Style.Margin, 130);
        }
        else
        {
            Path(canvas, in live, in ship, _encounter, Style.Margin, 62, canvas.Width - 2 * Style.Margin, 198);
            Numbers(canvas, in held, in now, _encounter, fate, Style.Margin, canvas.Width - Style.Margin, 264);
        }
    }

    private static Fate FateOf(in Orbit orbit, in ShipReadings ship) =>
        orbit.Periapsis < ship.BodyRadius ? Fate.Impact
        : orbit.Periapsis < ship.BodyRadius + ship.BodyAir ? Fate.InAir
        // Past the sphere's edge it is no longer this ellipse that she follows.
        : orbit.Apoapsis <= (ship.Body?.Reach ?? double.PositiveInfinity) && orbit.IsClosed ? Fate.Stable
        : Fate.Escape;

    private static void Numbers(
        DisplayCanvas canvas, in Orbit orbit, in ShipReadings ship, in Encounter? encounter, Fate fate, float left, float right, float y)
    {
        bool circular = orbit.Eccentricity < Circular;
        Altitude(canvas, left, right, y, "AP", orbit.Apoapsis - ship.BodyRadius, circular ? double.PositiveInfinity : orbit.TimeToApoapsis, Style.Text);
        y += NumbersRow;
        Altitude(canvas, left, right, y, "PE", orbit.Periapsis - ship.BodyRadius, circular ? double.PositiveInfinity : orbit.TimeToPeriapsis,
            fate is Fate.Impact or Fate.InAir ? Style.Warning : Style.Text);
        y += NumbersRow;
        if (encounter is { } next)
        {
            // In place of how long a round takes, which she will not finish, and how round it is.
            canvas.Text(left, y, $"{next.Body.Name.ToUpperInvariant()} IN", Number, Style.Good);
            Time(canvas, right, y, next.Seconds, Style.Good);
            y += NumbersRow;
            double pass = next.Path.Periapsis - next.Body.Radius;
            canvas.Text(left, y, "PASS AT", Number, Style.Dim);
            canvas.Text(right - 42, y, $"{pass / 1000:F0}", Number, pass < next.Body.Air ? Style.Warning : Style.Text, TextAlign.Right);
            canvas.Text(right, y + 0.8f * (Number - Unit), "km", Unit, Style.Dim, TextAlign.Right);
            y += NumbersRow;
            Inclination(canvas, in orbit, left, right, y);
            return;
        }
        canvas.Text(left, y, "PERIOD", Number, Style.Dim);
        Time(canvas, right, y, orbit.Period, Style.Text);
        y += NumbersRow;
        Inclination(canvas, in orbit, left, right, y);
        y += NumbersRow;
        canvas.Text(left, y, "ECC", Number, Style.Dim);
        canvas.Text(right, y, $"{orbit.Eccentricity:F4}", Number, Style.Text, TextAlign.Right);
    }

    private static void Inclination(DisplayCanvas canvas, in Orbit orbit, float left, float right, float y)
    {
        canvas.Text(left, y, "INCL", Number, Style.Dim);
        canvas.Text(right - 50, y, $"{orbit.Inclination:F2}", Number, Style.Text, TextAlign.Right);
        canvas.Text(right, y + 0.8f * (Number - Unit), "deg", Unit, Style.Dim, TextAlign.Right);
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

    // Hours, minutes and seconds, or days and hours from two days on.
    private static void Time(DisplayCanvas canvas, float right, float y, double seconds, Colour colour)
    {
        if (!double.IsFinite(seconds))
        {
            canvas.Text(right, y, "--", Number, Style.Dim, TextAlign.Right);
        }
        else if (seconds >= 48 * 3600)
        {
            long hours = (long)(seconds / 3600);
            canvas.Text(right, y, $"{hours / 24} d {hours % 24} h", Number, colour, TextAlign.Right);
        }
        else
        {
            int whole = (int)seconds;
            canvas.Text(right, y, $"{whole / 3600}:{whole / 60 % 60:D2}:{whole % 60:D2}", Number, colour, TextAlign.Right);
        }
    }

    // The planet, the path and the ship, as large as they go in the box. The ascending node
    // is to the right, where it stays however the ends wander. A moon that she is on her way
    // to is there twice: now, and, in its sphere of influence, as she gets to that.
    private static void Path(
        DisplayCanvas canvas, in Orbit orbit, in ShipInstruments ship, in Encounter? encounter, float left, float top, float width, float height)
    {
        double radius = ship.Live.BodyRadius;
        double air = radius + ship.Live.BodyAir;
        double here = orbit.DistanceAt(orbit.Angle);
        double farthest = orbit.IsClosed ? double.PositiveInfinity : Math.Max(Beyond * here, 2 * radius);
        Encounter? meeting = encounter is { Enters: true } ? encounter : null;
        if (meeting is { } there && !orbit.IsClosed)
        {
            farthest = Math.Max(farthest, there.Place.Length);
        }

        // What there is to fit in: the planet all round, the path, and the moons.
        double west = -radius, east = radius, south = -radius, north = radius;
        void Fit((double X, double Y) point, double around)
        {
            west = Math.Min(west, point.X - around);
            east = Math.Max(east, point.X + around);
            south = Math.Min(south, point.Y - around);
            north = Math.Max(north, point.Y + around);
        }
        for (int i = 0; i < Pieces; ++i)
        {
            if (At(in orbit, i, farthest) is { } point)
            {
                Fit(point, 0);
            }
        }
        ShipReadings now = ship.Live;
        bool Shown(CelestialBody moon, in Orbit path) =>
            meeting?.Body == moon || (path.IsClosed && path.Apoapsis > Toward * moon.HalfAxis);
        foreach (CelestialBody moon in now.Body?.Moons ?? [])
        {
            if (Shown(moon, in orbit))
            {
                Fit(orbit.Flatten(moon.At(now.Clock).Place), moon.Radius);
            }
        }
        (double X, double Y) met = default;
        if (meeting is { } ahead)
        {
            met = orbit.Flatten(ahead.Body.At(now.Clock + ahead.Seconds).Place);
            Fit(met, ahead.Body.Reach);
        }
        double scale = Math.Min((width - 2 * Around) / (east - west), (height - 2 * Around) / (north - south));
        float x = left + width / 2 - (float)((west + east) / 2 * scale);
        float y = top + height / 2 + (float)((south + north) / 2 * scale);

        Disc(canvas, x, y, Math.Max(SmallestPlanet, (float)(radius * scale)), s_planet);
        foreach (CelestialBody moon in now.Body?.Moons ?? [])
        {
            if (Shown(moon, in orbit))
            {
                (double X, double Y) at = orbit.Flatten(moon.At(now.Clock).Place);
                Disc(canvas, x + (float)(at.X * scale), y - (float)(at.Y * scale), Math.Max(SmallestPlanet, (float)(moon.Radius * scale)), Style.Dim);
            }
        }
        if (meeting is { } gate)
        {
            float metX = x + (float)(met.X * scale);
            float metY = y - (float)(met.Y * scale);
            canvas.Arc(metX, metY, (float)(gate.Body.Reach * scale), 0, 360, 2, Style.Dim);
            Disc(canvas, metX, metY, Math.Max(SmallestPlanet, (float)(gate.Body.Radius * scale)), Style.Good);
        }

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
