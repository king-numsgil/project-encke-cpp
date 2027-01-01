using Encke.Base.Hull;

namespace Encke.Tests;

/// <summary>What moves on the Vera Rubin: her legs, her fins, her seat and the pilot's stick, as gauges.</summary>
public sealed class HullTests : VeraRubinTests
{
    // Where a part is by the gauges now, from how it was modelled.
    private double At(string part)
    {
        ShipMovePlan move = Built.Plan.Moves!.Single(m => m.Part == part);
        return move.At(Read(move.Gauge));
    }

    [Fact]
    public void LegsAndFinsWaitForPowerAndGoAllTheWay()
    {
        // As the game begins they are where their switches have them.
        Run(0.1);
        Assert.Equal((-4.07, -10.69, -3, -0.5), (At("Leg_1_Inner"), At("Leg_1_Foot"), At("Fin_1"), At("Fin_1_Door")));
        Press("legs", "OUT");
        Press("fins", "OUT");
        Run(3);
        Assert.Equal((0, 0), (Read("legs_out"), Read("fins_out")));

        StartPower();
        Press("avionics_1", "A");

        // A foot turns once it is clear of the tail, and a fin waits for its door.
        Run(1);
        Assert.InRange(At("Leg_2_Inner"), -3.6, -3.2);
        Assert.Equal(-10.69, At("Leg_2_Foot"));
        Assert.InRange(At("Fin_3_Door"), -0.2, 0);
        Assert.Equal(-3, At("Fin_3"));
        Run(8);
        Assert.Equal((1, 1), (Read("legs_out"), Read("fins_out")));
        Assert.Equal((0, 0, 0, 0), (At("Leg_1_Inner"), At("Leg_1_Foot"), At("Fin_1"), At("Fin_1_Door")));

        // Back in from wherever they are, and no further without power.
        Press("legs", "STOWED");
        Run(2);
        double halfway = Read("legs_out");
        Assert.InRange(halfway, 0.7, 0.78);
        Press("avionics_1", "OFF");
        double stopped = Read("legs_out");
        Run(5);
        Assert.Equal(stopped, Read("legs_out"));
    }

    [Fact]
    public void TheSeatGoesBackInTheDarkAndGoesOnFromASave()
    {
        Run(0.1);
        Press("pilot_recline", "BACK");
        Run(1);
        double back = At("Seat_Couch");
        Assert.InRange(back, -22, -16);
        Assert.Equal(back, At("Seat_Dome"));
        Reload();
        Assert.Equal(back, At("Seat_Couch"));
        Run(4);
        Assert.Equal(-64, At("Seat_Couch"));
        Reload();
        Run(0.1);
        Assert.Equal(-64, At("Seat_Couch"));
    }

    [Fact]
    public void TheTailDoorsAreLiftedBeforeTheyTurn()
    {
        Assert.Equal((-0.18, -11.2), (At("Door_Candle_A_L"), At("Door_Candle_A_L_Carriage")));
        StartPower();
        Press("candle_power", "B");
        Press("candle_doors", "OPEN");
        Run(1);
        Assert.InRange(At("Door_Candle_A_L"), -0.10, -0.01);
        Assert.Equal(-11.2, At("Door_Candle_A_L_Carriage"));
        Run(6);
        Assert.Equal((0, 0), (At("Door_Candle_A_L"), At("Door_Candle_A_L_Carriage")));
    }

    [Theory]
    [InlineData(0, "legs", null, "needs seconds over 0")]
    [InlineData(1, "lges", null, "goes by the knob \"lges\"")]
    [InlineData(1, "legs", "avionics", "needs the knob or gauge \"avionics\"")]
    public void AnActuatorHasToMakeSense(double seconds, string knob, string? power, string complaint)
    {
        var files = new Dictionary<string, ActuatorFile> { ["a"] = new(knob, seconds, power is null ? null : [power]) };
        Assert.Contains(complaint, Assert.Throws<InvalidDataException>(() => Actuators.Check(files, Built.Plan.Knobs!, Built.Plan.Gauges!)).Message);
    }
}
