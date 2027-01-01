namespace Encke.Base.Hull;

/// <summary>
/// The stick and the throttle at the pilot's seat, which stand as the ship's controls do
/// (<see cref="SimShip.Controls"/>), whoever holds those: the pilot, or a mod's autopilot. They
/// are gauges that every ship that flies has, for the ship's file to move parts by.
/// </summary>
public sealed class PilotControls
{
    /// <summary>The stick to and fro: -1 away from the pilot, nose down, to 1 toward them.</summary>
    public const string Pitch = "stick_pitch";

    /// <summary>The stick from side to side: -1 left to 1 right.</summary>
    public const string Roll = "stick_roll";

    /// <summary>The throttle: 0, and for astern, to 1 ahead.</summary>
    public const string Throttle = "throttle_lever";

    /// <summary>Every one, for the ship's plan.</summary>
    public static IReadOnlyList<string> Gauges { get; } = [Pitch, Roll, Throttle];

    // A key asks for all of it at once. A hand takes this long from the middle to the end.
    private const double Seconds = 0.12;

    /// <summary>Moves them, every step.</summary>
    /// <param name="ship">A ship whose plan has the gauges.</param>
    /// <param name="seconds">How long the step is.</param>
    public static void Step(SimShip ship, double seconds)
    {
        FlightControls controls = ship.Controls;
        Toward(ship, Pitch, Math.Clamp(controls.Turn.X, -1, 1), seconds);
        Toward(ship, Roll, Math.Clamp(controls.Turn.Z, -1, 1), seconds);
        Toward(ship, Throttle, Math.Clamp(controls.Thrust, 0, 1), seconds);
    }

    private static void Toward(SimShip ship, string name, double wanted, double seconds)
    {
        if (ship.Gauge(name) is { } gauge && gauge.Value != wanted)
        {
            double most = seconds / Seconds;
            ship.SetGauge(name, gauge.Value + Math.Clamp(wanted - gauge.Value, -most, most));
        }
    }
}
