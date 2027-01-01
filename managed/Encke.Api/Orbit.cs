namespace Encke;

/// <summary>
/// The path that something takes about a planet or a moon while nothing but its gravity
/// moves it: an ellipse, or, too fast to come back, a hyperbola. It has the body's centre at
/// a focus.
/// </summary>
/// <remarks>
/// Distances are in metres from the body's centre; take off its radius for an altitude. Angles
/// are in degrees and grow the way it goes round. They count from the ascending node, where
/// it crosses the plane of the equator northward, or, over the equator itself, from the
/// world's +X. North is the world's +Y.
/// </remarks>
public readonly record struct Orbit
{
    private const double Degrees = 180 / Math.PI;

    /// <summary>How far from a circle it is: 0 for one, under 1 for an ellipse, 1 or more for a path that does not come back.</summary>
    public double Eccentricity { get; private init; }

    /// <summary>The lowest it gets.</summary>
    public double Periapsis { get; private init; }

    /// <summary>The highest it gets, or infinity if it does not come back.</summary>
    public double Apoapsis { get; private init; }

    /// <summary>The seconds it takes to go round once, or infinity.</summary>
    public double Period { get; private init; }

    /// <summary>
    /// The seconds until it is next at its lowest, or infinity if that is behind it for good.
    /// On a path that is all but a circle this says little, and jumps about.
    /// </summary>
    public double TimeToPeriapsis { get; private init; }

    /// <summary>The seconds until it is next at its highest, or infinity, with the same caution.</summary>
    public double TimeToApoapsis { get; private init; }

    /// <summary>How far its plane is tilted from the equator's: 0 to go round eastward over the equator, 90 over the poles, 180 westward.</summary>
    public double Inclination { get; private init; }

    /// <summary>Where it is now.</summary>
    public double Angle { get; private init; }

    /// <summary>Where its lowest point is.</summary>
    public double PeriapsisAngle { get; private init; }

    /// <summary>Whether it comes round again.</summary>
    public bool IsClosed => double.IsFinite(Period);

    /// <summary>How far from the centre the path is at an angle, or infinity where a hyperbola never gets.</summary>
    /// <param name="angle">In degrees, as <see cref="Angle"/>.</param>
    public double DistanceAt(double angle)
    {
        double part = 1 + Eccentricity * Math.Cos((angle - PeriapsisAngle) / Degrees);
        return part > 1e-9 ? Periapsis * (1 + Eccentricity) / part : double.PositiveInfinity;
    }

    // In its plane, unit: toward the node, and a quarter on from there.
    private Vec3 Node { get; init; }
    private Vec3 Across { get; init; }

    /// <summary>Where a place is as seen from over the path's plane, so that it goes round to the left.</summary>
    /// <param name="place">In metres from the body's centre, in the world's axes.</param>
    /// <returns>In metres: X toward an <see cref="Angle"/> of 0, and Y toward 90.</returns>
    public (double X, double Y) Flatten(Vec3 place) => (Dot(place, Node), Dot(place, Across));

    /// <summary>Where something will be that falls, with nothing but the body's gravity, and how it will move.</summary>
    /// <param name="place">In metres from the body's centre, in the world's axes, not at the centre.</param>
    /// <param name="velocity">In metres a second about the body, in the same axes.</param>
    /// <param name="pull">The body's gravitational parameter, in m³/s², over 0.</param>
    /// <param name="seconds">How long from now, 0 or more.</param>
    /// <returns>The same two, then. It falls through the ground as if there were none.</returns>
    public static (Vec3 Place, Vec3 Velocity) Fall(Vec3 place, Vec3 velocity, double pull, double seconds)
    {
        // By universal variables, which serve an ellipse and a hyperbola alike. What is
        // looked for is `way`, which grows by 1 over the distance a second; the time it takes
        // only grows with it, by the distance.
        double distance = place.Length;
        double root = Math.Sqrt(pull);
        double climbing = Dot(place, velocity) / root;
        double inverse = 2 / distance - Dot(velocity, velocity) / pull;
        if (!(seconds > 0))
        {
            return (place, velocity);
        }

        double c = 0, s = 0, far = distance;
        double Time(double way)
        {
            double square = way * way;
            (c, s) = Stumpff(inverse * square);
            far = square * c + climbing * way * (1 - inverse * square * s) + distance * (1 - inverse * square * c);
            return (square * way * s + climbing * square * c + distance * way * (1 - inverse * square * s)) / root;
        }

        // A way that takes long enough, and then between that and none: Newton's step where
        // it stays between and gets on, and half way where it does not. On a hyperbola the
        // time grows as an exponential, down which Newton goes one step at a time.
        double moved = double.PositiveInfinity;
        double low = 0;
        double high = root * seconds / distance;
        while (Time(high) < seconds)
        {
            low = high;
            high *= 2;
        }
        double way = high;
        for (int i = 0; i < 100; ++i)
        {
            // Too far along a hyperbola is more than a double holds, which is too long as well.
            double off = Time(way) - seconds;
            if (off <= 0)
            {
                low = way;
            }
            else
            {
                high = way;
            }
            double next = way - off * root / far;
            if (!(next > low && next < high && 2 * Math.Abs(next - way) < moved))
            {
                next = low + (high - low) / 2;
            }
            moved = Math.Abs(next - way);
            bool there = Math.Abs(next - way) <= 1e-15 * way;
            way = next;
            if (there)
            {
                break;
            }
        }
        Time(way);

        double squared = way * way;
        double f = 1 - squared * c / distance;
        double g = seconds - squared * way * s / root;
        double fRate = root * way * (inverse * squared * s - 1) / (far * distance);
        double gRate = 1 - squared * c / far;
        return (place * f + velocity * g, place * fRate + velocity * gRate);
    }

    // (1 - cos √z) / z and (√z - sin √z) / √z³, and what they become for z under 0.
    private static (double C, double S) Stumpff(double z)
    {
        if (Math.Abs(z) < 0.1)
        {
            // Near 0 the differences above have no digits left; the series has them all.
            double c = 0, s = 0, term = 0.5;
            for (int i = 1; i <= 8; ++i)
            {
                c += term;
                s += term / (2 * i + 1);
                term *= -z / ((2 * i + 1) * (2 * i + 2));
            }
            return (c, s);
        }
        double root = Math.Sqrt(Math.Abs(z));
        return z > 0
            ? ((1 - Math.Cos(root)) / z, (root - Math.Sin(root)) / (z * root))
            : ((Math.Cosh(root) - 1) / -z, (Math.Sinh(root) - root) / (-z * root));
    }

    /// <summary>The orbit of something from where it is and how it moves.</summary>
    /// <param name="place">In metres from the body's centre, in the world's axes.</param>
    /// <param name="velocity">In metres a second about the body, in the same axes.</param>
    /// <param name="pull">The body's gravitational parameter, in m³/s²: its surface gravity times its radius squared. The Earth's is 3.986e14.</param>
    /// <returns>The orbit, or null if nothing pulls or a number makes no sense.</returns>
    public static Orbit? From(Vec3 place, Vec3 velocity, double pull)
    {
        double distance = place.Length;
        if (!(pull > 0) || !double.IsFinite(pull) || !(distance > 0) || !place.IsFinite || !velocity.IsFinite)
        {
            return null;
        }

        // The angular momentum, along the plane's axis, and what is shared by the rest: over
        // the pull, how fast it climbs, and 1 over the ellipse's half length.
        Vec3 spin = Vec3.Cross(place, velocity);
        double turning = spin.Length;
        double climbing = Dot(place, velocity);
        double inverse = 2 / distance - Dot(velocity, velocity) / pull;

        // The eccentricity times the cosine and the sine of the angle from periapsis.
        double half = turning * turning / pull;
        double along = half / distance - 1;
        double across = turning * climbing / (pull * distance);
        double eccentricity = Math.Sqrt(along * along + across * across);
        double fromPeriapsis = Math.Atan2(across, along);

        double periapsis = half / (1 + eccentricity);
        double apoapsis = double.PositiveInfinity;
        double period = double.PositiveInfinity;
        double toPeriapsis = double.PositiveInfinity;
        double toApoapsis = double.PositiveInfinity;
        if (inverse > 0 && eccentricity < 1 + 1e-12)
        {
            // Kepler's equation, from the angle about the ellipse's middle.
            double rate = Math.Sqrt(pull * inverse) * inverse;
            double sine = climbing * Math.Sqrt(inverse / pull);
            double mean = Math.Atan2(sine, 1 - distance * inverse) - sine;
            apoapsis = (1 + eccentricity) / inverse;
            period = 2 * Math.PI / rate;
            toPeriapsis = Turn(-mean) / rate;
            toApoapsis = Turn(Math.PI - mean) / rate;
        }
        else if (inverse < 0 && eccentricity > 1 && climbing < 0)
        {
            // The same for a hyperbola, on its way in.
            double rate = Math.Sqrt(pull * -inverse) * -inverse;
            double sine = climbing * Math.Sqrt(-inverse / pull);
            toPeriapsis = -(sine - Math.Asinh(sine / eccentricity)) / rate;
        }

        // Axes in its plane, by the right hand: to the node, and a quarter round from there. One
        // that falls straight has no plane, and gets one through the poles.
        Vec3 axis = turning > 0 ? spin * (1 / turning) : Side(place);
        Vec3 node = Vec3.Cross(new Vec3(0, 1, 0), axis);
        node = node.Length > 1e-9 ? node * (1 / node.Length) : new Vec3(1, 0, 0);
        Vec3 quarter = Vec3.Cross(axis, node);
        double angle = Math.Atan2(Dot(place, quarter), Dot(place, node));

        return new Orbit
        {
            Eccentricity = eccentricity,
            Periapsis = periapsis,
            Apoapsis = apoapsis,
            Period = period,
            TimeToPeriapsis = toPeriapsis,
            TimeToApoapsis = toApoapsis,
            Inclination = Math.Acos(Math.Clamp(axis.Y, -1, 1)) * Degrees,
            Angle = Turn(angle) * Degrees,
            PeriapsisAngle = Turn(angle - fromPeriapsis) * Degrees,
            Node = node,
            Across = quarter,
        };
    }

    private static double Dot(Vec3 a, Vec3 b) => a.X * b.X + a.Y * b.Y + a.Z * b.Z;

    // At right angles to a direction, and level if it can be.
    private static Vec3 Side(Vec3 direction)
    {
        Vec3 side = Vec3.Cross(direction, new Vec3(0, 1, 0));
        return side.Length > 1e-9 * direction.Length ? side * (1 / side.Length) : new Vec3(1, 0, 0);
    }

    // An angle as one from 0 to a whole turn.
    private static double Turn(double angle)
    {
        double turn = Math.IEEERemainder(angle, 2 * Math.PI);
        return turn < 0 ? turn + 2 * Math.PI : turn;
    }
}
