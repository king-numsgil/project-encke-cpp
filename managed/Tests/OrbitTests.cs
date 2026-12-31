namespace Encke.Tests;

/// <summary>What <see cref="Orbit"/> makes of a place and a velocity, against the textbook's formulas.</summary>
public class OrbitTests
{
    private const double Pull = 3.986e14;
    private const double Low = 6.771e6;
    private const double High = 8.371e6;

    // How fast it is where it is `distance` away, on an ellipse between the two.
    private static double Speed(double distance) => Math.Sqrt(Pull * (2 / distance - 2 / (Low + High)));

    private static double Round => 2 * Math.PI * Math.Sqrt(Math.Pow((Low + High) / 2, 3) / Pull);

    private static void Near(double expected, double actual, double within) => Assert.InRange(actual, expected - within, expected + within);

    [Fact]
    public void AnEllipseReadsTheSameFromEitherEnd()
    {
        // Eastward over the equator: from +X toward -Z.
        Orbit low = Orbit.From(new Vec3(Low, 0, 0), new Vec3(0, 0, -Speed(Low)), Pull)!.Value;
        Orbit high = Orbit.From(new Vec3(-High, 0, 0), new Vec3(0, 0, Speed(High)), Pull)!.Value;
        foreach (Orbit orbit in new[] { low, high })
        {
            Assert.True(orbit.IsClosed);
            Near(Low, orbit.Periapsis, 1e-3);
            Near(High, orbit.Apoapsis, 1e-3);
            Near((High - Low) / (High + Low), orbit.Eccentricity, 1e-12);
            Near(Round, orbit.Period, 1e-6);
            Near(0, orbit.Inclination, 1e-9);
            Near(High, orbit.DistanceAt(180), 1e-3);
            Near((Low + High) / 2 * (1 - orbit.Eccentricity * orbit.Eccentricity), orbit.DistanceAt(90), 1e-3);
        }
        Near(Round / 2, low.TimeToApoapsis, 1e-6);
        Near(Round / 2, high.TimeToPeriapsis, 1e-6);
        Near(0, low.Angle, 1e-9);
        Near(180, high.Angle, 1e-9);
    }

    [Fact]
    public void TimesCountDownAsItGoesRound()
    {
        // Stepped a quarter of the way, on a tilted orbit, by nothing but its gravity.
        double tilt = 62 * Math.PI / 180;
        var place = new Vec3(Low, 0, 0);
        var velocity = new Vec3(0, Math.Sin(tilt), -Math.Cos(tilt)) * Speed(Low);
        Orbit start = Orbit.From(place, velocity, Pull)!.Value;
        const double Step = 0.05;
        int steps = (int)(Round / 4 / Step);
        for (int i = 0; i < steps; ++i)
        {
            Vec3 Fall(Vec3 at) => at * (-Pull / Math.Pow(at.Length, 3));
            Vec3 here = Fall(place);
            place += (velocity + here * (Step / 2)) * Step;
            velocity += (here + Fall(place)) * (Step / 2);
        }
        Orbit now = Orbit.From(place, velocity, Pull)!.Value;
        Near(62, now.Inclination, 1e-6);
        Near(start.TimeToApoapsis - steps * Step, now.TimeToApoapsis, 1e-3);
        Near(Round - steps * Step, now.TimeToPeriapsis, 1e-3);
        Near(place.Length, now.DistanceAt(now.Angle), 1e-3);
        Near(Low, now.Periapsis, 0.1);
        Assert.InRange(now.Angle, 90, 120);
    }

    [Fact]
    public void ACircleHasNoLowestPoint()
    {
        Orbit orbit = Orbit.From(new Vec3(0, 0, Low), new Vec3(Math.Sqrt(Pull / Low), 0, 0), Pull)!.Value;
        Near(0, orbit.Eccentricity, 1e-12);
        Near(Low, orbit.Periapsis, 1e-3);
        Near(Low, orbit.Apoapsis, 1e-3);
        Assert.True(double.IsFinite(orbit.TimeToPeriapsis) && double.IsFinite(orbit.PeriapsisAngle));
    }

    [Fact]
    public void ThatWhichLeavesDoesNotComeBack()
    {
        double fast = 1.5 * Math.Sqrt(2 * Pull / Low);
        Orbit leaving = Orbit.From(new Vec3(Low, 0, 0), new Vec3(100, 0, -fast), Pull)!.Value;
        Assert.False(leaving.IsClosed);
        Assert.True(leaving.Eccentricity > 1);
        Assert.Equal(double.PositiveInfinity, leaving.Apoapsis);
        Assert.Equal(double.PositiveInfinity, leaving.TimeToPeriapsis);
        Assert.Equal(double.PositiveInfinity, leaving.DistanceAt(leaving.PeriapsisAngle + 180));

        // On its way in, as long before as after.
        Orbit coming = Orbit.From(new Vec3(Low, 0, 0), new Vec3(-100, 0, -fast), Pull)!.Value;
        Assert.InRange(coming.TimeToPeriapsis, 1, 100);
        Near(leaving.Periapsis, coming.Periapsis, 1e-3);
    }

    [Fact]
    public void OneAtRestFallsStraightDown()
    {
        Orbit orbit = Orbit.From(new Vec3(0, Low, 0), default, Pull)!.Value;
        Near(1, orbit.Eccentricity, 1e-12);
        Near(0, orbit.Periapsis, 1e-3);
        Near(Low, orbit.Apoapsis, 1e-3);
        Near(orbit.Period / 2, orbit.TimeToPeriapsis, 1e-6);

        Assert.Null(Orbit.From(new Vec3(Low, 0, 0), default, 0));
        Assert.Null(Orbit.From(default, default, Pull));
        Assert.Null(Orbit.From(new Vec3(double.NaN, 0, 0), default, Pull));
    }
}
