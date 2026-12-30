using Encke.Base.Cooling;
using Encke.Base.Power;

namespace Encke.Tests;

/// <summary>The Vera Rubin's cooling, with her power on and her torch armed, for the lever to light.</summary>
public class CoolingTests : VeraRubinTests
{
    public CoolingTests()
    {
        StartPower();
        ArmTorch();
    }

    [Fact]
    public void HeatMeltsALoopInHalfAMinuteAndHoldsIt()
    {
        double before = Read("power_draw");
        Press("loop_1", "HEAT");
        Assert.Equal(before + 5e6, Read("power_draw"), 1);
        Run(28);
        Assert.Equal(0, Read("loop_1_molten"));
        Run(4);
        Assert.Equal((1, 0), (Read("loop_1_molten"), Read("loop_2_molten")));

        // Then for little.
        Run(60);
        Assert.Equal(500, Read("loop_1_lithium"), 1.0);
        Assert.InRange(Read("power_draw") - before, 1e4, 1e5);

        // Left alone, it takes a quarter of an hour to freeze.
        Press("loop_1", "OFF");
        Run(10 * 60);
        Assert.Equal(1, Read("loop_1_molten"));
        Run(10 * 60);
        Assert.Equal(0, Read("loop_1_molten"));
    }

    // However long before the tick it was, the heater counts for that tick alone.
    [Theory]
    [InlineData(1)]
    [InlineData(3)]
    [InlineData(5)]
    public void APressWaitsForTheTickAndCountsForNothingBefore(int stepsAfterATick)
    {
        Steps(stepsAfterATick);
        Turn("loop_1", "HEAT");
        double cold = Read("loop_1_lithium");
        Steps(SystemClock.StepsPerTick - stepsAfterATick);
        Assert.Equal(cold, Read("loop_1_lithium"));
        Steps(1);
        Assert.Equal(cold + 5e6 * 0.1 / 9.2e5, Read("loop_1_lithium"), 1e-6);
    }

    [Fact]
    public void APumpOnFrozenLithiumTripsUntilReset()
    {
        Press("pump_1", "ON");
        Assert.Equal(("OFF", 1), (Position("pump_1"), Read("pump_1_trip")));
        Press("loop_1", "HEAT");
        Run(32);
        Press("pump_1", "ON");
        Assert.Equal("OFF", Position("pump_1"));
        Press("cooling_reset", "RESET");
        Press("pump_1", "ON");
        Assert.Equal(("OFF", "ON", 0), (Position("cooling_reset"), Position("pump_1"), Read("pump_1_trip")));
        Assert.Equal(5e5, Read("pump_1_draw"));
    }

    [Fact]
    public void TheTorchNeedsALoopThatFlows()
    {
        Lever(1);
        Run(1);
        Assert.Equal(0, Read("torch_lit"));
        Lever(0);
        StartLoops(1);
        Lever(0.4);
        Run(1);
        Assert.Equal((1, 4.0), (Read("torch_lit"), Read("torch_rate")));
    }

    [Fact]
    public void OnePumpALoopCarriesCruiseAndFourTheBoost()
    {
        StartLoops(1, 3);
        Assert.InRange(Read("torch_cooled_rate"), 10.5, 11.5);
        Lever(1);
        Run(600);
        Assert.Equal(0, Read("torch_heat"));
        Assert.InRange(Read("hull_1"), 1950, 1980);
        Assert.Equal(Read("hull_1"), Read("hull_2"), 1e-9);
        Assert.InRange(Read("pump_1_draw"), 1.5e6, 1.8e6);

        // All four share it, at half a megawatt each.
        Press("pump_2", "ON");
        Press("pump_4", "ON");
        Assert.Equal(5e5, Read("pump_1_draw"));

        // Boosted, into the yellow in eight seconds or so, and never the red.
        Lever(1, boost: true);
        Run(6);
        Assert.InRange(Read("hull_1"), 1970, 2000);
        Run(4);
        Assert.InRange(Read("hull_1"), 2000, 2050);
        Run(300);
        Assert.InRange(Read("hull_1"), 2100, 2200);
        Assert.Equal((0, 1), (Read("torch_heat"), Read("torch_lit")));
    }

    [Fact]
    public void OnePumpALoopIsTooFewForTheBoost()
    {
        StartLoops(1, 4);
        Lever(1, boost: true);
        Run(4);
        Assert.InRange(Read("torch_heat"), 0.3, 0.8);
        Run(6);
        Assert.Equal((1, 0), (Read("torch_trip"), Read("torch_lit")));

        // It stays out until RESET, and by then the loops have taken its heat. Then
        // the lever has to come back once.
        Run(10);
        Assert.Equal((0, 0), (Read("torch_heat"), Read("torch_lit")));
        Press("cooling_reset", "RESET");
        Run(1);
        Assert.Equal((0, 0), (Read("torch_trip"), Read("torch_lit")));
        Lever(0);
        Run(0.1);
        Lever(1);
        Run(1);
        Assert.Equal(1, Read("torch_lit"));
    }

    [Fact]
    public void WithABusLostSheStillCruisesAndWithALoopLostAtHalf()
    {
        StartLoops(1, 2, 3, 4);
        Lever(1);
        Run(60);
        Press("bank_4", "OFF");
        Run(60);
        Assert.Equal((0, 0, 1), (Read("pump_2_draw"), Read("torch_heat"), Read("torch_lit")));

        // One loop: its half of the hull settles at the limit at some 5 Hz, and the
        // other cools.
        Press("bank_4", "COOL");
        Run(13);
        Press("bank_4", "B");
        Press("pump_1", "OFF");
        Press("pump_2", "OFF");
        Lever(0.52);
        Run(600);
        Assert.InRange(Read("hull_2"), 1980, 2010);
        Assert.InRange(Read("hull_1"), 500, 1100);
        Lever(1);
        Run(20);
        Assert.Equal((1, 0), (Read("torch_trip"), Read("torch_lit")));
    }

    [Fact]
    public void WithNoFlowTheTorchTripsInSeconds()
    {
        StartLoops(1, 2, 3, 4);
        Lever(1);
        Run(5);
        foreach (int pump in (int[])[1, 2, 3, 4])
        {
            Turn($"pump_{pump}", "OFF");
        }
        Run(2);
        Assert.Equal(1, Read("torch_lit"));
        Run(2);
        Assert.Equal((0, 1), (Read("torch_lit"), Read("torch_trip")));

        // Nothing takes the heat, so clearing it does not last.
        Press("cooling_reset", "RESET");
        Assert.Equal(1, Read("torch_trip"));
    }

    [Fact]
    public void AStoppedLoopCoolsWithTheHull()
    {
        StartLoops(1, 2, 3, 4);
        Lever(1);
        Run(600);
        Lever(0);
        Run(1);
        foreach (int pump in (int[])[1, 2])
        {
            Press($"pump_{pump}", "OFF");
        }
        Run(7 * 60);
        Assert.InRange(Read("hull_1"), 950, 1050);
        Assert.Equal(Read("hull_1"), Read("loop_1_lithium"), 5.0);
        Assert.Equal(Read("loop_2_lithium"), Read("loop_1_lithium"), 1.0);
    }

    [Fact]
    public void TheBatteryFeedsNoHeater()
    {
        foreach (int bank in (int[])[1, 2, 3, 4])
        {
            Press($"bank_{bank}", "OFF");
        }
        Press("loop_1", "HEAT");
        Assert.Equal((0, 0), (Read("cooling_a_feed"), Read("cooling_a_draw")));
        Assert.Equal((double)Trip.None, Read("cells_trip"));
    }

    [Fact]
    public void SteppingMakesNoGarbage()
    {
        StartLoops(1, 2, 3, 4);
        Lever(1);
        Run(5);
        long before = GC.GetAllocatedBytesForCurrentThread();
        Run(5);
        Assert.Equal(0, GC.GetAllocatedBytesForCurrentThread() - before);
    }

    [Fact]
    public void AFileThatMakesNoSenseIsRefused()
    {
        CoolingFile file = Built.Cooling!;
        IReadOnlyList<KnobPlan> knobs = Built.Plan.Knobs!;
        void Refused(CoolingFile with, IReadOnlyList<KnobPlan> on, string complaint) =>
            Assert.Contains(complaint, Assert.Throws<InvalidDataException>(() => CoolingSystem.Check(with, Built.Power, on)).Message);
        Refused(file with { Pumps = file.Pumps with { Two = 1 } }, knobs, "two no less");
        Refused(file with { Hull = file.Hull with { Danger = 1900 } }, knobs, "the hull's danger");
        Refused(file, [.. knobs.Where(k => k.Name != "loop_2")], "a knob \"loop_2\" with the positions OFF, HEAT");
    }
}
