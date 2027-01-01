namespace Encke.Tests;

/// <summary>Falling along a path, and where it goes from one sphere of influence into another, against small steps.</summary>
public class EncounterTests
{
    private const double Turn = 2 * Math.PI;

    private static BodyPlan Ball(double radius, double gravity, OrbitPlan? orbit = null) =>
        new(default, radius, gravity, new Vec3(1, 1, 1), 1, 0, 64, null, orbit);

    // The Earth and the Moon, and a Sun for them, as the game has them.
    private static (CelestialBody Earth, CelestialBody Moon) System()
    {
        var world = new SimWorld("space") { Adding = "test" };
        CelestialBody sun = world.AddStar("sun", new StarPlan(default, 1, new Vec3(1, 1, 1), 695700000, 274.2));
        CelestialBody earth = world.AddBody("earth", Ball(6371000, 9.82, new OrbitPlan(sun, 149598023000, 0.0167, 23.44, -63.8, 120.6, 211.6)));
        return (earth, world.AddBody("moon", Ball(1737400, 1.625, new OrbitPlan(earth, 384400000, 0.0549, 27.9, -58, 23, 116))));
    }

    private static double Dot(Vec3 a, Vec3 b) => a.X * b.X + a.Y * b.Y + a.Z * b.Z;

    [Theory]
    [InlineData(0, 1)]
    [InlineData(100, 1.2)]
    [InlineData(-500, 0.9)]
    [InlineData(0, 1.4142135623730951)] // a parabola, all but
    [InlineData(-3000, 2)]
    public void FallingIsSteppingWithoutTheSteps(double up, double round)
    {
        const double Pull = 3.986e14;
        var place = new Vec3(7e6, 1e5, -2e5);
        Vec3 velocity = new Vec3(0, 0.6, -0.8) * (round * Math.Sqrt(Pull / place.Length)) + place * (up / place.Length);
        (Vec3 At, Vec3 Going) stepped = (place, velocity);
        const double Step = 0.02;
        for (int i = 0; i < 150000; ++i)
        {
            static Vec3 Fall(Vec3 at) => at * (-Pull / Math.Pow(at.Length, 3));
            Vec3 here = Fall(stepped.At);
            Vec3 next = stepped.At + (stepped.Going + here * (Step / 2)) * Step;
            stepped = (next, stepped.Going + (here + Fall(next)) * (Step / 2));
        }
        (Vec3 at, Vec3 going) = Orbit.Fall(place, velocity, Pull, 150000 * Step);
        Assert.InRange((at - stepped.At).Length, 0, 0.5);
        Assert.InRange((going - stepped.Going).Length, 0, 1e-3);

        // To the letter: what an orbit keeps, it keeps however long it falls.
        foreach (double seconds in new[] { 1.0, 1e4, 1e6, 3e7 })
        {
            (at, going) = Orbit.Fall(place, velocity, Pull, seconds);
            double energy = Dot(velocity, velocity) / 2 - Pull / place.Length;
            Assert.Equal(energy, Dot(going, going) / 2 - Pull / at.Length, 1e-9 * Pull / place.Length);
            Vec3 spin = Vec3.Cross(place, velocity);
            Assert.InRange((Vec3.Cross(at, going) - spin).Length, 0, 1e-8 * spin.Length);
        }
        Assert.Equal((place, velocity), Orbit.Fall(place, velocity, Pull, 0));
    }

    [Fact]
    public void AMoonGoesRoundAsKeplerHasIt()
    {
        (CelestialBody earth, CelestialBody moon) = System();
        (Vec3 place, Vec3 velocity) = moon.At(0);
        Orbit orbit = Orbit.From(place, velocity, earth.Pull)!.Value;
        Assert.Equal(384400000 * (1 - 0.0549), orbit.Periapsis, 1e-3);
        Assert.Equal(0.0549, orbit.Eccentricity, 1e-12);
        Assert.Equal(27.9, orbit.Inclination, 1e-9);
        Assert.Equal(23, orbit.PeriapsisAngle, 1e-7);
        Assert.Equal(116, orbit.Angle, 1e-7);

        // Anywhere along it, what it is by its angle is what it is by falling there.
        foreach (double clock in new[] { 1e3, 1e6, 5e6 })
        {
            (Vec3 at, Vec3 going) = moon.At(clock);
            (Vec3 fallen, Vec3 then) = Orbit.Fall(place, velocity, earth.Pull, clock);
            Assert.InRange((at - fallen).Length, 0, 1);
            Assert.InRange((going - then).Length, 0, 1e-5);
        }
        Assert.InRange((moon.At(Turn / moon.Rate).Place - place).Length, 0, 1e-3);
    }

    // From low orbit to where the Moon will be, half an ellipse later.
    private static (Vec3 Place, Vec3 Velocity, double Seconds) Transfer(CelestialBody earth, CelestialBody moon)
    {
        double low = earth.Radius + 400000;
        double seconds = 0;
        double far = 0;
        for (int i = 0; i < 20; ++i)
        {
            far = moon.At(seconds).Place.Length;
            seconds = Math.PI * Math.Sqrt(Math.Pow((low + far) / 2, 3) / earth.Pull);
        }
        (Vec3 there, Vec3 going) = moon.At(seconds);
        Vec3 place = there * (-low / there.Length);
        Vec3 normal = Vec3.Cross(there, going);
        Vec3 along = Vec3.Cross(normal, place);
        return (place, along * (Math.Sqrt(earth.Pull * (2 / low - 2 / (low + far))) / along.Length), seconds);
    }

    [Fact]
    public void AWayToTheMoonIsFoundWhereStepsFindIt()
    {
        (CelestialBody earth, CelestialBody moon) = System();
        (Vec3 place, Vec3 velocity, double arrives) = Transfer(earth, moon);
        Encounter meeting = Encounter.Next(earth, place, velocity, 0)!.Value;
        Assert.Same(moon, meeting.Body);
        Assert.True(meeting.Enters);
        Assert.InRange(meeting.Seconds, 0.6 * arrives, arrives);

        // The first second in which it is inside, by looking at every one near there.
        double Gap(double t) => (Orbit.Fall(place, velocity, earth.Pull, t).Place - moon.At(t).Place).Length - moon.Reach;
        for (double t = 0; t < meeting.Seconds - 1; t += 500)
        {
            Assert.True(Gap(t) > 0, $"inside already after {t} s");
        }
        Assert.True(Gap(meeting.Seconds - 0.01) > 0);
        Assert.True(Gap(meeting.Seconds + 0.01) < 0);

        // Aimed at its middle, it comes down on it, and faster than it takes to stay.
        Assert.False(meeting.Path.IsClosed);
        Assert.InRange(meeting.Path.Periapsis, 0, moon.Radius);

        // A little later, and it is the same crossing. With the Moon elsewhere, or not as far
        // out, there is none.
        (Vec3 on, Vec3 then) = Orbit.Fall(place, velocity, earth.Pull, 50000);
        Encounter again = Encounter.Next(earth, on, then, 50000)!.Value;
        Assert.Equal(meeting.Seconds - 50000, again.Seconds, 0.1);
        Assert.Equal(meeting.Path.Periapsis, again.Path.Periapsis, 1000.0);
        Assert.Null(Encounter.Next(earth, place, velocity, 1e6));
        Assert.Null(Encounter.Next(earth, place, velocity * 0.9, 0));
    }

    [Fact]
    public void AWayOutGoesToTheBodyAbove()
    {
        (CelestialBody earth, CelestialBody moon) = System();
        double low = moon.Radius + 100000;
        var place = new Vec3(0, low, 0);
        var velocity = new Vec3(1.5 * moon.CircularSpeed(low), 0, 0);
        Encounter leaving = Encounter.Next(moon, place, velocity, 1e5)!.Value;
        Assert.Same(earth, leaving.Body);
        Assert.False(leaving.Enters);
        Assert.Equal(moon.Reach, leaving.Place.Length, 5.0);
        Assert.Equal(moon.Reach, Orbit.Fall(place, velocity, moon.Pull, leaving.Seconds).Place.Length, 5.0);

        // About the Earth it is as far as the Moon is, give or take the sphere.
        Vec3 from = leaving.Place + moon.At(1e5 + leaving.Seconds).Place;
        Assert.Equal(from.Length, leaving.Path.DistanceAt(leaving.Path.Angle), 1.0);

        // Round and round it stays, and from a stretched ellipse it leaves as well.
        Assert.Null(Encounter.Next(moon, place, new Vec3(moon.CircularSpeed(low), 0, 0), 1e5));
        double far = 1.5 * moon.Reach;
        var stretched = new Vec3(Math.Sqrt(moon.Pull * (2 / low - 2 / (low + far))), 0, 0);
        Assert.True(Orbit.From(place, stretched, moon.Pull)!.Value.IsClosed);
        Assert.Same(earth, Encounter.Next(moon, place, stretched, 1e5)!.Value.Body);

        // One that meets the ground first goes nowhere.
        Assert.Null(Encounter.Next(moon, place * 2, new Vec3(0, -velocity.X, 0), 1e5));
    }

    [Fact]
    public void TheEarthIsLeftForTheSun()
    {
        (CelestialBody earth, _) = System();
        var place = new Vec3(0, 0, 7e6);
        var velocity = new Vec3(0, 2 * earth.CircularSpeed(7e6), 0);
        Encounter leaving = Encounter.Next(earth, place, velocity, 0)!.Value;
        Assert.Same(earth.Around, leaving.Body);
        Assert.InRange(leaving.Path.Periapsis, 1e10, 1.6e11);
        Assert.Null(Encounter.Next(earth.Around!, earth.At(0).Place * 1.1, earth.At(0).Velocity, 0));
    }
}
