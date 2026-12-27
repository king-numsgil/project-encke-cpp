namespace Encke.Base.Flight;

/// <summary>What a ship's engines can do, from the module that has them (<see cref="Shipbuilding.EnginesFile"/>) and the whole ship's mass.</summary>
/// <param name="DriveG">The main drive's full thrust, in g, or 0 for one that is simulated (<see cref="Drive.TorchSystem"/>).</param>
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
    public double RcsAcceleration => RcsAccelerationAt(WetMass);

    /// <summary>The same for a ship that has burned some of its fuel.</summary>
    /// <param name="mass">What it weighs, in kilograms.</param>
    public double RcsAccelerationAt(double mass) => 2 * RcsStationNewtons / mass;

    /// <summary>
    /// The RCS's about any axis, in radians a second squared. Speeding up for
    /// half the time covers a quarter turn, and slowing down the other.
    /// </summary>
    public double TurnAcceleration => 4 * Math.PI / (HalfTurnSeconds * HalfTurnSeconds);

    /// <summary>The rate that half a turn peaks at, in radians a second.</summary>
    public double TurnRate => TurnAcceleration * (0.5 * HalfTurnSeconds);
}
