namespace Encke;

/// <summary>
/// Three numbers in double precision: a position, a velocity, a spin. What is
/// in it, its unit and its frame are said wherever one is used.
/// </summary>
/// <param name="X">The first.</param>
/// <param name="Y">The second.</param>
/// <param name="Z">The third.</param>
public readonly record struct Vec3(double X, double Y, double Z)
{
    /// <summary>Its length.</summary>
    public double Length => Math.Sqrt(X * X + Y * Y + Z * Z);

    /// <summary>Whether no part is infinite or not a number.</summary>
    public bool IsFinite => double.IsFinite(X) && double.IsFinite(Y) && double.IsFinite(Z);

    /// <summary>Every part kept between two limits.</summary>
    /// <param name="least">The lower limit.</param>
    /// <param name="most">The upper limit, not under <paramref name="least"/>.</param>
    public Vec3 Clamp(double least, double most) =>
        new(Math.Clamp(X, least, most), Math.Clamp(Y, least, most), Math.Clamp(Z, least, most));

    /// <summary>The sum, part by part.</summary>
    public static Vec3 operator +(Vec3 a, Vec3 b) => new(a.X + b.X, a.Y + b.Y, a.Z + b.Z);

    /// <summary>The difference, part by part.</summary>
    public static Vec3 operator -(Vec3 a, Vec3 b) => new(a.X - b.X, a.Y - b.Y, a.Z - b.Z);

    /// <summary>Every part times a number.</summary>
    public static Vec3 operator *(Vec3 a, double b) => new(a.X * b, a.Y * b, a.Z * b);
}
