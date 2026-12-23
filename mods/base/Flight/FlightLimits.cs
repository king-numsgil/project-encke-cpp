namespace Encke.Base.Flight;

/// <summary>What a ship's engines can do. <c>config/flight.json</c> says what each value is for.</summary>
/// <param name="DriveG">The main drive's full thrust, in g.</param>
/// <param name="BoostG">The same while boosted.</param>
/// <param name="RcsStationNewtons">The push of one of the two RCS stations.</param>
/// <param name="WetMass">The ship's mass, fuel and all, in kilograms.</param>
/// <param name="HalfTurnSeconds">The time that half a turn takes, from rest to rest.</param>
public sealed record FlightLimits(double DriveG, double BoostG, double RcsStationNewtons, double WetMass, double HalfTurnSeconds)
{
    // Metres a second squared.
    private const double StandardGravity = 9.80665;

    /// <summary>The main drive's, in metres a second squared.</summary>
    public double DriveAcceleration => DriveG * StandardGravity;

    /// <summary>The boosted drive's, in metres a second squared.</summary>
    public double BoostAcceleration => BoostG * StandardGravity;

    /// <summary>The RCS's along any axis, in metres a second squared.</summary>
    public double RcsAcceleration => 2 * RcsStationNewtons / WetMass;

    /// <summary>
    /// The RCS's about any axis, in radians a second squared. Speeding up for
    /// half the time covers a quarter turn, and slowing down the other.
    /// </summary>
    public double TurnAcceleration => 4 * Math.PI / (HalfTurnSeconds * HalfTurnSeconds);

    /// <summary>The rate that half a turn peaks at, in radians a second.</summary>
    public double TurnRate => TurnAcceleration * (0.5 * HalfTurnSeconds);

    /// <summary>Reads and checks the mod's file.</summary>
    /// <exception cref="InvalidDataException">It does not read, or has a value that no ship can fly on.</exception>
    public static FlightLimits Read(ModContext mod)
    {
        const string File = "config/flight.json";
        FlightLimits limits = mod.ReadJson<FlightLimits>(File);
        if (!(limits.WetMass > 0 && limits.HalfTurnSeconds > 0))
        {
            throw new InvalidDataException($"{File}: wet_mass and half_turn_seconds must be over 0");
        }
        return limits;
    }
}
