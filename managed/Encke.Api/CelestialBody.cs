namespace Encke;

/// <summary>
/// A star, a planet or a moon of a game: what ships go about. It pulls on everything in its
/// sphere of influence and on nothing outside, where the body it goes round itself does.
/// </summary>
/// <remarks>
/// Places are in metres and velocities in metres a second, in the world's axes, which never
/// turn: +Y is north. From <see cref="SimWorld.AddBody"/> and <see cref="ShipReadings.Body"/>.
/// The same body is the same object for a whole game.
/// </remarks>
public sealed class CelestialBody
{
    private readonly List<CelestialBody> _moons = [];

    internal CelestialBody(int index, string fullName, Vec3 position, double radius, double surfaceGravity, double air, OrbitPlan? orbit)
    {
        Index = index;
        FullName = fullName;
        Radius = radius;
        SurfaceGravity = surfaceGravity;
        Air = air;
        _position = position;
        if (orbit is null)
        {
            return;
        }

        Around = orbit.Around;
        HalfAxis = orbit.HalfAxis;
        Eccentricity = orbit.Eccentricity;
        Rate = Math.Sqrt(Around.Pull / HalfAxis) / HalfAxis;
        Reach = HalfAxis * Math.Pow(Pull / Around.Pull, 0.4);

        // Along the node and a quarter on from there, and then along the ellipse.
        (double sinNode, double cosNode) = Math.SinCos(orbit.Node * (Math.PI / 180));
        (double sinTilt, double cosTilt) = Math.SinCos(orbit.Inclination * (Math.PI / 180));
        (double sinLow, double cosLow) = Math.SinCos(orbit.Periapsis * (Math.PI / 180));
        var node = new Vec3(cosNode, 0, -sinNode);
        var across = new Vec3(-sinNode * cosTilt, sinTilt, -cosNode * cosTilt);
        Lowest = node * cosLow + across * sinLow;
        Onward = across * cosLow - node * sinLow;

        // The angle from the lowest point, then about the ellipse's middle, then by time.
        (double sin, double cos) = Math.SinCos((orbit.Start - orbit.Periapsis) * (Math.PI / 180));
        double middle = Math.Atan2(Math.Sqrt(1 - Eccentricity * Eccentricity) * sin, Eccentricity + cos);
        Mean = middle - Eccentricity * Math.Sin(middle);
        Around._moons.Add(this);
    }

    // Where one without an orbit stands, in the world.
    private readonly Vec3 _position;

    /// <summary>Its place among the game's stars and bodies.</summary>
    internal int Index { get; }

    /// <summary>What it was added as, after the id of the mod that did: <c>base:earth</c>.</summary>
    public string FullName { get; }

    /// <summary>What it was added as: <c>earth</c>.</summary>
    public string Name => FullName[(FullName.IndexOf(':') + 1)..];

    /// <summary>In metres.</summary>
    public double Radius { get; }

    /// <summary>Its pull at the radius, in metres a second squared.</summary>
    public double SurfaceGravity { get; }

    /// <summary>How high its atmosphere reaches over the radius, in metres; 0 if it has none.</summary>
    public double Air { get; }

    /// <summary>Its gravitational parameter, in m³/s²: what its pull is at any distance, times that squared.</summary>
    public double Pull => SurfaceGravity * Radius * Radius;

    /// <summary>What it goes round, or null for one that stands still.</summary>
    public CelestialBody? Around { get; }

    /// <summary>What goes round it, in the order they were added.</summary>
    public IReadOnlyList<CelestialBody> Moons => _moons;

    /// <summary>How far its sphere of influence goes from its centre, in metres. Infinite for one that goes round nothing.</summary>
    public double Reach { get; } = double.PositiveInfinity;

    /// <summary>Half the long way across its orbit, in metres, or 0 without one.</summary>
    public double HalfAxis { get; }

    /// <summary>How far from a circle its orbit is, 0 to under 1.</summary>
    public double Eccentricity { get; }

    // Of its orbit: toward the lowest point, a quarter on from it, the mean anomaly at a
    // clock of 0, and what that grows by in a second.
    internal Vec3 Lowest { get; }
    internal Vec3 Onward { get; }
    internal double Mean { get; }
    internal double Rate { get; }

    /// <summary>Where it is, and how it moves, about what it goes round.</summary>
    /// <param name="clock">When, as <see cref="ShipReadings.Clock"/>.</param>
    /// <returns>From the centre of <see cref="Around"/>. One without an orbit stands in the world's frame.</returns>
    public (Vec3 Place, Vec3 Velocity) At(double clock)
    {
        if (Around is null)
        {
            return (_position, default);
        }
        double mean = Math.IEEERemainder(Mean + Rate * clock, 2 * Math.PI);
        double middle = mean + Math.CopySign(Eccentricity, mean);
        for (int i = 0; i < 30; ++i)
        {
            double step = (middle - Eccentricity * Math.Sin(middle) - mean) / (1 - Eccentricity * Math.Cos(middle));
            middle -= step;
            if (Math.Abs(step) < 1e-15)
            {
                break;
            }
        }
        (double sin, double cos) = Math.SinCos(middle);
        double narrow = Math.Sqrt(1 - Eccentricity * Eccentricity);
        double speed = HalfAxis * Rate / (1 - Eccentricity * cos);
        return (Lowest * (HalfAxis * (cos - Eccentricity)) + Onward * (HalfAxis * narrow * sin),
            Lowest * (-speed * sin) + Onward * (speed * narrow * cos));
    }

    /// <summary>
    /// How fast something goes round it in a circle, in metres a second. Give a ship this,
    /// level with the ground, and she stays at her altitude; at rest she falls.
    /// </summary>
    /// <param name="distance">From its centre, in metres, over 0.</param>
    /// <returns>The speed, or 0 around a body that pulls on nothing.</returns>
    public double CircularSpeed(double distance) => Math.Sqrt(Pull / distance);

    /// <summary>Its <see cref="FullName"/>.</summary>
    public override string ToString() => FullName;
}
