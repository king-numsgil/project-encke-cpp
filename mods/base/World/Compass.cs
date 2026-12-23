namespace Encke.Base.World;

/// <summary>
/// The directions at a point of a globe: which way is up, north and east. The
/// globe's north is the world's +Y, and it turns eastward, from +X toward -Z.
/// </summary>
public readonly struct Compass
{
    /// <summary>Those at a latitude and longitude.</summary>
    /// <param name="latitude">Degrees north of the equator.</param>
    /// <param name="longitude">Degrees east of +X.</param>
    public Compass(double latitude, double longitude)
    {
        (double sinLatitude, double cosLatitude) = Math.SinCos(latitude * (Math.PI / 180));
        (double sinLongitude, double cosLongitude) = Math.SinCos(longitude * (Math.PI / 180));
        Up = new Vec3(cosLatitude * cosLongitude, sinLatitude, -cosLatitude * sinLongitude);
        North = new Vec3(-sinLatitude * cosLongitude, cosLatitude, sinLatitude * sinLongitude);
        East = new Vec3(-sinLongitude, 0, -cosLongitude);
    }

    /// <summary>Away from the globe's centre.</summary>
    public Vec3 Up { get; }

    /// <summary>Along the ground, toward its pole.</summary>
    public Vec3 North { get; }

    /// <summary>Along the ground, the way the globe turns.</summary>
    public Vec3 East { get; }

    /// <summary>
    /// How a ship is turned there, its pilot's head up: from the ship's frame,
    /// whose bow is +Y and whose pilot has -Z overhead, into the world's.
    /// </summary>
    /// <param name="heading">Where the bow points: degrees from north, by way of east.</param>
    /// <param name="pitch">How far above the level, in degrees.</param>
    public Quat Facing(double heading, double pitch)
    {
        (double sinHeading, double cosHeading) = Math.SinCos(heading * (Math.PI / 180));
        (double sinPitch, double cosPitch) = Math.SinCos(pitch * (Math.PI / 180));
        Vec3 level = North * cosHeading + East * sinHeading;
        Vec3 bow = level * cosPitch + Up * sinPitch;
        Vec3 back = level * sinPitch - Up * cosPitch;
        return Quat.FromAxes(Vec3.Cross(bow, back), bow, back);
    }
}
