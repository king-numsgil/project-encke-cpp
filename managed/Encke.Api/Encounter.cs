namespace Encke;

/// <summary>
/// Where a path next goes from one sphere of influence into another: past the edge of the
/// body's it is about, or into one of its moons'. From then on another body pulls.
/// </summary>
/// <param name="Body">Whose sphere it goes into.</param>
/// <param name="Enters">Whether that is a moon's of the body it is about now. If not, it leaves that body for the one it goes round.</param>
/// <param name="Seconds">How long until then.</param>
/// <param name="Place">Where it will be then, in metres from the centre of the body it is about now, in the world's axes.</param>
/// <param name="Path">The path it takes from there, about <paramref name="Body"/>. Its times count from the crossing.</param>
public readonly record struct Encounter(CelestialBody Body, bool Enters, double Seconds, Vec3 Place, Orbit Path)
{
    // The most often a path is looked at, in seconds, and the most times. A path that runs
    // along the edge of a sphere for hours would otherwise take for ever.
    private const double Finest = 60;
    private const int Most = 4000;

    /// <summary>Looks ahead along a path, with nothing but gravity, for as long as it takes to go round once.</summary>
    /// <remarks>It follows the path and the moons through some hundred places. Do it a few times a second and not every frame.</remarks>
    /// <param name="body">What it is about.</param>
    /// <param name="place">Where it is now, in metres from that body's centre, in the world's axes.</param>
    /// <param name="velocity">How it moves about that body, in metres a second.</param>
    /// <param name="clock">When that is, as <see cref="ShipReadings.Clock"/>.</param>
    /// <returns>The first crossing, or null if there is none, or the path meets the ground before.</returns>
    public static Encounter? Next(CelestialBody body, Vec3 place, Vec3 velocity, double clock)
    {
        ArgumentNullException.ThrowIfNull(body);
        if (Orbit.From(place, velocity, body.Pull) is not { } orbit)
        {
            return null;
        }

        CelestialBody? into = null;
        double when = double.PositiveInfinity;
        if (body.Around is { } above)
        {
            when = Outward(orbit, body, place, velocity, body.Reach);
            into = double.IsFinite(when) ? above : null;
        }
        double horizon = Math.Min(when, orbit.Period);
        foreach (CelestialBody moon in body.Moons)
        {
            double enters = Meeting(orbit, body, place, velocity, clock, moon, horizon);
            if (enters < when)
            {
                when = horizon = enters;
                into = moon;
            }
        }
        if (into is null || (orbit.Periapsis < body.Radius && when > orbit.TimeToPeriapsis))
        {
            return null;
        }

        (Vec3 at, Vec3 going) = Orbit.Fall(place, velocity, body.Pull, when);
        bool inward = into != body.Around;
        (Vec3 centre, Vec3 moving) = inward ? into.At(clock + when) : body.At(clock + when);
        Orbit? next = inward
            ? Orbit.From(at - centre, going - moving, into.Pull)
            : Orbit.From(at + centre, going + moving, into.Pull);
        return next is { } path ? new Encounter(into, inward, when, at, path) : null;
    }

    // The seconds until it is next on its way out past a distance, or infinity.
    private static double Outward(in Orbit orbit, CelestialBody body, Vec3 place, Vec3 velocity, double distance)
    {
        if (!(orbit.Apoapsis > distance))
        {
            return double.PositiveInfinity;
        }
        // It climbs all the way from the lowest point to the highest, so halving finds it.
        bool climbing = Dot(place, velocity) >= 0;
        double from = climbing && place.Length < distance ? 0 : orbit.TimeToPeriapsis;
        if (!double.IsFinite(from))
        {
            return double.PositiveInfinity;
        }
        double to;
        if (orbit.IsClosed)
        {
            to = from > 0 ? from + orbit.Period / 2 : orbit.TimeToApoapsis;
        }
        else
        {
            double step = 1;
            while (Orbit.Fall(place, velocity, body.Pull, from + step).Place.Length < distance)
            {
                step *= 2;
            }
            to = from + step;
        }
        return Halve(from, to, t => Orbit.Fall(place, velocity, body.Pull, t).Place.Length > distance);
    }

    // The seconds until it goes into a moon's sphere, before a limit, or infinity.
    private static double Meeting(in Orbit orbit, CelestialBody body, Vec3 place, Vec3 velocity, double clock, CelestialBody moon, double limit)
    {
        // The moon keeps between two distances, and so does its sphere: nowhere else is there
        // anything to meet.
        double inner = moon.HalfAxis * (1 - moon.Eccentricity) - moon.Reach;
        double outer = moon.HalfAxis * (1 + moon.Eccentricity) + moon.Reach;
        if (orbit.Apoapsis < inner || orbit.Periapsis > outer)
        {
            return double.PositiveInfinity;
        }

        // Out there neither goes faster than this, so they cannot close a gap sooner than it
        // takes at that speed: no step jumps over a meeting.
        inner = Math.Max(inner, orbit.Periapsis);
        double energy = Dot(velocity, velocity) / 2 - body.Pull / place.Length;
        double most = Math.Sqrt(Math.Max(0, 2 * (energy + body.Pull / inner)))
            + moon.HalfAxis * moon.Rate * Math.Sqrt((1 + moon.Eccentricity) / (1 - moon.Eccentricity));

        double Gap(double t)
        {
            Vec3 at = Orbit.Fall(place, velocity, body.Pull, t).Place;
            return (at - moon.At(clock + t).Place).Length - moon.Reach;
        }

        double time = 0;
        bool jumped = false;
        for (int i = 0; i < Most && time < limit; ++i)
        {
            if (Orbit.Fall(place, velocity, body.Pull, time).Place.Length < inner * (1 - 1e-9))
            {
                // Down where the moon never comes. Once a round it climbs back out.
                double again = jumped ? double.PositiveInfinity : Outward(orbit, body, place, velocity, inner);
                if (!(again > time))
                {
                    return double.PositiveInfinity;
                }
                time = again;
                jumped = true;
                continue;
            }
            double gap = Gap(time);
            double next = time + Math.Max(gap / most, Finest);
            if (gap <= 0)
            {
                return time;
            }
            if (next < limit && Gap(next) <= 0)
            {
                return Halve(time, next, t => Gap(t) <= 0);
            }
            time = next;
        }
        return double.PositiveInfinity;
    }

    // When something that is not so at the first time and is at the second comes to be so.
    private static double Halve(double before, double after, Func<double, bool> so)
    {
        for (int i = 0; i < 60 && after - before > 1e-3; ++i)
        {
            double middle = before + (after - before) / 2;
            if (so(middle))
            {
                after = middle;
            }
            else
            {
                before = middle;
            }
        }
        return after;
    }

    private static double Dot(Vec3 a, Vec3 b) => a.X * b.X + a.Y * b.Y + a.Z * b.Z;
}
