namespace Encke.Base.Pages;

/// <summary>
/// The stars of a made-up galaxy, going round. The outer ones move as fast as those further
/// in, which Vera Rubin measured and nobody could explain by what shines: there is a halo
/// around it that cannot be seen.
/// </summary>
public sealed class Galaxy
{
    /// <summary>A star's own, which stays the same.</summary>
    /// <param name="Radius">From the middle, in parts of the disc's radius.</param>
    /// <param name="Phase">Where on its way round it is at time 0, in radians.</param>
    /// <param name="Size">In parts of the largest star's.</param>
    public readonly record struct Star(float Radius, double Phase, float Size);

    /// <summary>Where a star is now.</summary>
    /// <param name="X">In the disc's plane, in parts of its radius.</param>
    /// <param name="Y">Across from that.</param>
    /// <param name="Light">How bright it is, 0 to 1: the arms are where stars shine, and move on through them.</param>
    public readonly record struct Place(float X, float Y, float Light);

    // How far out the speed has come to half of its full value.
    private const double Core = 0.06;

    // How many scale lengths of the disc there are to its edge: more crowd the stars to
    // the middle.
    private const double Crowding = 3;

    // Two arms, wound this many radians from the middle to the edge, and how fast they turn,
    // as the stars do at the radius where the two agree.
    private const int Arms = 2;
    private const double Winding = 7;
    private const double ArmRadius = 0.6;

    private readonly Star[] _stars;
    private readonly double _speed;

    /// <summary>Scatters the stars, the same for the same number of them every time.</summary>
    /// <param name="stars">How many.</param>
    /// <param name="turn">How long a star at the edge takes to go round, in seconds.</param>
    public Galaxy(int stars, double turn)
    {
        _speed = 2 * Math.PI * (1 + Core) / turn;
        var random = new Random(1928);
        _stars = new Star[stars];
        for (int i = 0; i < stars; ++i)
        {
            // Thinner outward, as the light of real discs is.
            double radius = -Math.Log(1 - random.NextDouble() * (1 - Math.Exp(-Crowding))) / Crowding;
            double size = random.NextDouble();
            _stars[i] = new Star((float)Math.Max(0.02, radius), 2 * Math.PI * random.NextDouble(), (float)(0.35 + 0.65 * size * size * size));
        }
    }

    /// <summary>All of them, from no particular one on.</summary>
    public ReadOnlySpan<Star> Stars => _stars;

    /// <summary>How fast stars move at a radius, in radii of the disc a second: soon as fast as they ever do.</summary>
    /// <param name="radius">In parts of the disc's.</param>
    public double SpeedAt(double radius) => _speed * radius / (radius + Core);

    /// <summary>Where a star is.</summary>
    /// <param name="star">One of <see cref="Stars"/>.</param>
    /// <param name="seconds">When.</param>
    public Place At(in Star star, double seconds)
    {
        double angle = star.Phase + seconds * SpeedAt(star.Radius) / star.Radius;

        // The arms turn as one, and do not wind up as the stars would if they were always
        // the same ones.
        double arm = seconds * SpeedAt(ArmRadius) / ArmRadius - Winding * Math.Sqrt(star.Radius);
        double near = 0.5 + 0.5 * Math.Cos(Arms * (angle - arm));
        return new Place((float)(star.Radius * Math.Cos(angle)), (float)(star.Radius * Math.Sin(angle)), (float)(0.12 + 0.88 * near * near));
    }
}
