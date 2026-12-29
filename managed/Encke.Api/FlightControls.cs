namespace Encke;

/// <summary>
/// What a pilot asks of a ship, each part -1 to 1; anything past that is
/// clamped. Directions are the pilot's lying back for a burn, as the view domes
/// show them: ahead is the ship's +Y, right its -X and up its -Z.
/// </summary>
/// <param name="Turn">
/// Pitch, yaw and roll: nose up, nose right, right side down. They are turns by the
/// right hand about the ship's -X, +Z and +Y.
/// </param>
/// <param name="Thrust">Ahead, the main drive's; astern, the RCS's, since the drive has no reverse.</param>
/// <param name="Boost">Full thrust ahead is the boosted one. Nothing without thrust, and nothing astern.</param>
/// <param name="Right">Sideways, on the RCS.</param>
/// <param name="Up">Toward the top of the pilot's head, on the RCS.</param>
/// <param name="Assist">
/// Flight assist: <paramref name="Turn"/> asks for a turn rate, which the RCS
/// works toward, and centred it stops the turn. Off, it is torque, and the ship
/// keeps whatever spin it has. Drift is never cancelled in either.
/// </param>
public readonly record struct FlightControls(Vec3 Turn, double Thrust, bool Boost, double Right, double Up, bool Assist)
{
    /// <summary>Hands off, with flight assist as given.</summary>
    /// <param name="assist">Whether it is on.</param>
    public static FlightControls Centred(bool assist) => new(default, 0, false, 0, 0, assist);

    /// <summary>Whether no part is infinite or not a number.</summary>
    public bool IsFinite => Turn.IsFinite && double.IsFinite(Thrust) && double.IsFinite(Right) && double.IsFinite(Up);
}
