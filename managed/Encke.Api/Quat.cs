using System.Text.Json.Serialization;

namespace Encke;

/// <summary>
/// A rotation in double precision, as a unit quaternion. Which frame it goes
/// from and to is said wherever one is used.
/// </summary>
/// <param name="W">The cosine of half the angle.</param>
/// <param name="X">The axis's X, times the sine of half the angle.</param>
/// <param name="Y">The axis's Y, likewise.</param>
/// <param name="Z">The axis's Z, likewise.</param>
[JsonConverter(typeof(QuatJsonConverter))]
public readonly record struct Quat(double W, double X, double Y, double Z)
{
    /// <summary>No rotation.</summary>
    public static Quat Identity => new(1, 0, 0, 0);

    /// <summary>Whether it is one that can turn anything: no part infinite or not a number, and of length 1.</summary>
    public bool IsUnit => Math.Abs(W * W + X * X + Y * Y + Z * Z - 1) < 1e-6;

    /// <summary>
    /// The rotation that takes the three axes to these directions, which must be
    /// of length 1, at right angles, and right-handed: <paramref name="x"/>
    /// across <paramref name="y"/> gives <paramref name="z"/>.
    /// </summary>
    /// <param name="x">Where +X goes.</param>
    /// <param name="y">Where +Y goes.</param>
    /// <param name="z">Where +Z goes.</param>
    /// <exception cref="ArgumentException">They are not such directions.</exception>
    public static Quat FromAxes(Vec3 x, Vec3 y, Vec3 z)
    {
        if (!((Vec3.Cross(x, y) - z).Length < 1e-6 && Math.Abs(x.Length - 1) < 1e-6 && Math.Abs(y.Length - 1) < 1e-6))
        {
            throw new ArgumentException($"{x}, {y} and {z} are not three right-handed axes at right angles");
        }

        // From the largest part, so that nothing is divided by one near 0.
        double w4 = x.X + y.Y + z.Z;
        double x4 = x.X - y.Y - z.Z;
        double y4 = y.Y - x.X - z.Z;
        double z4 = z.Z - x.X - y.Y;
        double largest = Math.Max(Math.Max(w4, x4), Math.Max(y4, z4));
        double part = Math.Sqrt(largest + 1) * 0.5;
        double scale = 0.25 / part;
        Quat turned = largest == w4 ? new Quat(part, (y.Z - z.Y) * scale, (z.X - x.Z) * scale, (x.Y - y.X) * scale)
            : largest == x4 ? new Quat((y.Z - z.Y) * scale, part, (x.Y + y.X) * scale, (z.X + x.Z) * scale)
            : largest == y4 ? new Quat((z.X - x.Z) * scale, (x.Y + y.X) * scale, part, (y.Z + z.Y) * scale)
            : new Quat((x.Y - y.X) * scale, (z.X + x.Z) * scale, (y.Z + z.Y) * scale, part);

        double length = Math.Sqrt(turned.W * turned.W + turned.X * turned.X + turned.Y * turned.Y + turned.Z * turned.Z);
        return new Quat(turned.W / length, turned.X / length, turned.Y / length, turned.Z / length);
    }

    /// <summary>The same rotation the other way: from the frame it goes to back to the one it goes from. For one of length 1.</summary>
    public Quat Inverse => new(W, -X, -Y, -Z);

    /// <summary>A direction or an offset, turned.</summary>
    /// <param name="v">In the frame it goes from.</param>
    /// <returns>The same in the frame it goes to.</returns>
    public Vec3 Rotate(Vec3 v)
    {
        var axis = new Vec3(X, Y, Z);
        Vec3 across = Vec3.Cross(axis, v);
        return v + (across * W + Vec3.Cross(axis, across)) * 2;
    }
}
