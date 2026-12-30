using Encke.Base.Flight;

namespace Encke.Tests;

/// <summary>The game mod's flight controller and seat, without the engine.</summary>
public class FlightTests
{
    private const double Step = 1.0 / 60;

    // The pilot's directions in the ship's frame.
    private static readonly Vec3 s_ahead = new(0, 1, 0);
    private static readonly Vec3 s_up = new(0, 0, -1);
    private static readonly Vec3 s_right = new(-1, 0, 0);

    private static readonly FlightLimits s_limits = new(3, 6, 32000, 270000, 20);
    private static readonly FlightControls s_centred = FlightControls.Centred(assist: true);

    private static double Dot(Vec3 a, Vec3 b) => a.X * b.X + a.Y * b.Y + a.Z * b.Z;
    private static Vec3 Cross(Vec3 a, Vec3 b) => new(a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X);

    // Which way `direction` starts to move when asked to turn.
    private static Vec3 Swing(Vec3 turn, Vec3 direction) =>
        Cross(FlightController.Fly(s_limits, s_centred with { Turn = turn }, default, Step).Spin, direction);

    private static Vec3 Push(FlightControls controls) => FlightController.Fly(s_limits, in controls, default, Step).Acceleration;

    [Fact]
    public void TheLimitsFollowFromTheConfig()
    {
        Assert.Equal(3 * 9.80665, s_limits.DriveAcceleration);
        Assert.Equal(64000.0 / 270000, s_limits.RcsAcceleration);
        // Half a turn: up to the peak rate over ten seconds and back down.
        Assert.Equal(Math.PI, s_limits.TurnRate * 10, 1e-12);
    }

    [Fact]
    public void TheControlsTurnTheShipThePilotsWay()
    {
        Assert.True(Dot(Swing(new Vec3(1, 0, 0), s_ahead), s_up) > 0);      // nose up
        Assert.True(Dot(Swing(new Vec3(0, 1, 0), s_ahead), s_right) > 0);   // nose right
        Assert.True(Dot(Swing(new Vec3(0, 0, 1), s_up), s_right) > 0);      // top goes right
    }

    [Fact]
    public void TheControlsPushTheShipThePilotsWay()
    {
        double rcs = s_limits.RcsAcceleration;
        Assert.Equal(s_ahead * s_limits.DriveAcceleration, Push(s_centred with { Thrust = 1 }));
        Assert.Equal(s_ahead * s_limits.DriveAcceleration, Push(s_centred with { Thrust = 5 }));
        Assert.Equal(s_ahead * -rcs, Push(s_centred with { Thrust = -1 }));
        Assert.Equal(s_ahead * s_limits.BoostAcceleration, Push(s_centred with { Thrust = 1, Boost = true }));
        Assert.Equal(s_ahead * (0.5 * s_limits.BoostAcceleration), Push(s_centred with { Thrust = 0.5, Boost = true }));
        Assert.Equal(default, Push(s_centred with { Boost = true }));
        Assert.Equal(s_ahead * -rcs, Push(s_centred with { Thrust = -1, Boost = true }));
        Assert.Equal(s_right * rcs, Push(s_centred with { Right = 1 }));
        Assert.Equal(s_up * rcs, Push(s_centred with { Up = 1 }));
    }

    [Fact]
    public void ASimulatedDriveGivesWhatItSaysAndTheThrustersPushWhatIsLeft()
    {
        Vec3 With(FlightControls controls) => FlightController.Fly(s_limits, in controls, default, Step, new MainDrive(4, 135000)).Acceleration;
        Assert.Equal(s_ahead * 4, With(s_centred with { Thrust = 0.5, Boost = true }));
        // What it gives with the lever astern, as candles idle, stays.
        Assert.Equal(s_ahead * (4 - 2 * s_limits.RcsAcceleration), With(s_centred with { Thrust = -1 }));
        Assert.Equal(s_right * (2 * s_limits.RcsAcceleration), FlightController.Fly(
            s_limits, s_centred with { Right = 1 }, default, Step, new MainDrive(0, 135000)).Acceleration);
    }

    [Fact]
    public void AssistReachesTheRateAskedAndStopsDeadAndRawKeepsItsSpin()
    {
        Vec3 spin = default;
        void Run(FlightControls controls, int steps)
        {
            for (int i = 0; i < steps; ++i)
            {
                spin = FlightController.Fly(s_limits, in controls, spin, Step).Spin;
            }
        }

        // Half a stick, half the rate, which takes 5 s to reach.
        FlightControls half = s_centred with { Turn = new Vec3(0.5, 0, 0) };
        Run(half, 150);
        Assert.Equal(0.25 * s_limits.TurnRate, FlightController.PilotRates(spin).X, 1e-2);
        Run(half, 300);
        Assert.Equal(0.5 * s_limits.TurnRate, FlightController.PilotRates(spin).X, 1e-12);
        Run(s_centred, 360);
        Assert.Equal(0, spin.Length);

        FlightControls raw = FlightControls.Centred(assist: false);
        Run(raw with { Turn = new Vec3(0, 0, 1) }, 60);
        Vec3 spinning = spin;
        Assert.True(FlightController.PilotRates(spinning).Z > 0);
        Run(raw, 300);
        Assert.Equal(spinning, spin);
    }

    [Fact]
    public void TenSecondsOfStickAndTenOfNoneIsHalfATurn()
    {
        double angle = 0;
        Vec3 spin = default;
        for (int i = 0; i < 1202; ++i)
        {
            FlightControls controls = s_centred with { Turn = new Vec3(i < 600 ? 1 : 0, 0, 0) };
            spin = FlightController.Fly(s_limits, in controls, spin, Step).Spin;
            angle += FlightController.PilotRates(spin).X * Step;
        }
        Assert.Equal(Math.PI, angle, 0.01);
        Assert.Equal(0, spin.Length, 1e-9);
    }

    [Fact]
    public void OnlyThePilotMovesTheControls()
    {
        var helm = new Helm();
        var ship = new ShipId(1);
        var anna = new PlayerId(1);
        var ben = new PlayerId(2);
        FlightControls burn = s_centred with { Thrust = 1 };

        // Nobody is in the seat, and nobody is not a pilot either.
        Assert.False(helm.Fly(ship, anna, in burn));
        Assert.False(helm.Fly(ship, PlayerId.None, in burn));
        Assert.Equal(s_centred, helm.Controls(ship));

        Assert.True(helm.Take(ship, anna));
        Assert.True(helm.Take(ship, anna));
        Assert.False(helm.Take(ship, ben));
        Assert.True(helm.Fly(ship, anna, in burn));
        Assert.False(helm.Fly(ship, ben, in s_centred));
        Assert.Equal(burn, helm.Controls(ship));

        // Flight assist is a switch of its own, which moving the rest leaves alone.
        Assert.False(helm.ToggleAssist(ship, ben));
        Assert.True(helm.ToggleAssist(ship, anna));
        Assert.True(helm.Fly(ship, anna, in burn));
        Assert.Equal(burn with { Assist = false }, helm.Controls(ship));

        // Another ship is another seat.
        Assert.True(helm.Take(new ShipId(2), ben));
        Assert.Equal(s_centred, helm.Controls(new ShipId(2)));

        helm.Leave(ship, ben);
        Assert.Equal(anna, helm.Pilot(ship));
        helm.Leave(ship, anna);
        Assert.Equal(FlightControls.Centred(assist: false), helm.Controls(ship));
        Assert.True(helm.Take(ship, ben));
    }
}
