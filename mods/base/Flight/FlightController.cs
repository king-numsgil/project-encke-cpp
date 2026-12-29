namespace Encke.Base.Flight;

/// <summary>What the engines do over one step, in the ship's frame: what <see cref="SimShip.Fly"/> takes.</summary>
/// <param name="Acceleration">In metres a second squared.</param>
/// <param name="Spin">At the step's end, in radians a second.</param>
public readonly record struct FlightDemand(Vec3 Acceleration, Vec3 Spin);

/// <summary>A main drive that is simulated, over one step: a <see cref="Drive.TorchSystem"/>, with a <see cref="Drive.CandleSystem"/> if there is one.</summary>
/// <param name="Acceleration">What it gives with the lever as it is, in metres a second squared. Candles that idle push at any.</param>
/// <param name="Mass">What the ship weighs, in kilograms, which gets less as it burns.</param>
public readonly record struct MainDrive(double Acceleration, double Mass);

/// <summary>Turns what the pilot asks into what the engines do.</summary>
public static class FlightController
{
    /// <summary>Decides one step. It keeps nothing between two.</summary>
    /// <param name="limits">What the ship can do.</param>
    /// <param name="controls">What is asked of it.</param>
    /// <param name="spin">How it turns now, in radians a second and its own frame.</param>
    /// <param name="seconds">The step's length.</param>
    /// <param name="main">The main drive, or null for one that is not simulated and gives what <paramref name="limits"/> says.</param>
    public static FlightDemand Fly(FlightLimits limits, in FlightControls controls, Vec3 spin, double seconds, MainDrive? main = null)
    {
        Vec3 turn = controls.Turn.Clamp(-1, 1);
        double right = Math.Clamp(controls.Right, -1, 1);
        double up = Math.Clamp(controls.Up, -1, 1);
        double thrust = Math.Clamp(controls.Thrust, -1, 1);

        // Each axis has its own thrusters, so each is limited alone.
        double most = limits.TurnAcceleration * seconds;
        Vec3 now = PilotRates(spin);
        Vec3 change = controls.Assist ? (turn * limits.TurnRate - now).Clamp(-most, most) : turn * most;

        double rcs = main is { } weighed ? limits.RcsAccelerationAt(weighed.Mass) : limits.RcsAcceleration;
        double drive = controls.Boost ? limits.BoostAcceleration : limits.DriveAcceleration;
        // A simulated drive may push with the lever at zero or astern, as candles idle.
        double ahead = thrust < 0 ? thrust * rcs : main is null ? thrust * drive : 0;
        ahead += main?.Acceleration ?? 0;

        // Ahead is the ship's +Y, right its -X and up its -Z. The rates go back
        // to the ship's frame the way they came.
        return new FlightDemand(new Vec3(-right * rcs, ahead, -up * rcs), PilotRates(now + change));
    }

    /// <summary>
    /// A spin in the ship's frame as pitch, yaw and roll rates, or those as a
    /// spin: it is its own inverse. Pitch turns ahead toward up, yaw ahead
    /// toward right and roll up toward right, which are turns about the ship's
    /// -X, +Z and +Y.
    /// </summary>
    public static Vec3 PilotRates(Vec3 spin) => new(-spin.X, spin.Z, spin.Y);
}
