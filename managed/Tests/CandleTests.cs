using Encke.Base.Drive;
using Encke.Base.Ports;
using Encke.Base.Shipbuilding;

namespace Encke.Tests;

/// <summary>The Vera Rubin's candles: their start, their thrust, their heat, and the neon that is both.</summary>
public class CandleTests : VeraRubinTests
{
    private const double G = 9.80665;

    private double Banks => Read("bank_1_charge") + Read("bank_2_charge") + Read("bank_3_charge") + Read("bank_4_charge");

    private CandleStage Stage(char candle) => (CandleStage)Read($"candle_{candle}_stage");
    private CandleHold Hold(char candle) => (CandleHold)Read($"candle_{candle}_hold");

    // Up to where only HEAT is missing.
    private void Prepare()
    {
        StartPower();
        Press("candle_power", "B");
        Press("candle_doors", "OPEN");
        Press("candle_neon", "AUTO");
        Press("candle_field", "ON");
        Run(6);
    }

    private void Light(string candles)
    {
        foreach (char candle in candles)
        {
            Turn($"candle_{candle}", "HEAT");
        }
        Run(10.5);
        foreach (char candle in candles)
        {
            Turn($"candle_{candle}", "LIGHT");
        }
        Run(0.2);
    }

    [Fact]
    public void OneIsHeatedBehindShutDoorsAndLitOnceTheyAreOpen()
    {
        Run(0.2);
        Assert.Equal(CandleHold.Power, Hold('a'));
        StartPower();
        Assert.Equal(CandleHold.Power, Hold('a'));
        Press("candle_power", "B");
        Assert.Equal(CandleHold.Field, Hold('a'));
        Press("candle_field", "ON");
        Run(3);
        Assert.Equal((CandleHold.None, 1), (Hold('a'), Read("candle_field_checked")));

        // LIGHT before it is hot goes back to HEAT, and so it does behind the doors.
        double tank = Read("tank_neon");
        Press("candle_a", "LIGHT");
        Assert.Equal(("HEAT", CandleStage.Heating), (Position("candle_a"), Stage('a')));
        Run(10);
        Assert.Equal((CandleStage.Hot, CandleHold.Doors), (Stage('a'), Hold('a')));
        Press("candle_a", "LIGHT");
        Assert.Equal(("HEAT", CandleStage.Hot), (Position("candle_a"), Stage('a')));

        // It waits there, and takes no neon, though that is on.
        Press("candle_neon", "AUTO");
        Run(60);
        Assert.Equal((CandleStage.Hot, 0, tank, 0), (Stage('a'), Read("candle_doors_open"), Read("tank_neon"), Thrust));
        Press("candle_neon", "OFF");
        Press("candle_doors", "OPEN");
        Run(5);
        Assert.Equal(CandleHold.Doors, Hold('a'));
        Run(1);
        Assert.Equal((CandleHold.Neon, 1), (Hold('a'), Read("candle_doors_open")));
        Press("candle_neon", "AUTO");
        Assert.Equal(CandleHold.None, Hold('a'));
        Press("candle_a", "LIGHT");
        Assert.Equal(("LIGHT", CandleStage.Lit, CandleStage.Out), (Position("candle_a"), Stage('a'), Stage('b')));

        // They do not shut on it.
        Press("candle_doors", "SHUT");
        Assert.Equal(("OPEN", 1), (Position("candle_doors"), Read("candle_doors_open")));
    }

    [Fact]
    public void BackAtHeatTheyGoOutAndAreKeptHot()
    {
        Prepare();
        Light("abcd");
        Press("engine_lever", "CANDLES");
        Lever(1);
        Run(4);
        Assert.InRange(Thrust, 9.26e6, 9.28e6);
        foreach (string candle in CandleNames.Candle)
        {
            Turn(candle, "HEAT");
        }
        Run(0.2);
        double tank = Read("tank_neon");

        // At idle and held at once with the least that takes, though the lever is full.
        Assert.All("abcd", c => Assert.Equal((CandleStage.Hot, 0.08), (Stage(c), Math.Round(Read($"candle_{c}_density"), 9))));
        Assert.Equal((0, 0), (Thrust, Read("candle_flow_now")));
        Assert.InRange(Read("candle_draw"), 0.037e9, 0.0371e9);

        // The doors shut on them now, and they stay hot.
        Press("candle_doors", "SHUT");
        Run(10);
        Assert.Equal((0, CandleStage.Hot, CandleHold.Doors, tank), (Read("candle_doors_open"), Stage('a'), Hold('a'), Read("tank_neon")));

        // And they light again with nothing to wait for but the doors.
        Press("candle_doors", "OPEN");
        Run(6);
        Press("candle_a", "LIGHT");
        Assert.Equal(CandleStage.Lit, Stage('a'));
    }

    [Theory]
    [InlineData("a", 0.62e9)]
    [InlineData("abcd", 2.5e9)]
    public void TheBanksPayToHeatThemAndNotToBurnThem(string candles, double energy)
    {
        Prepare();
        double before = Banks;
        double most = 0;
        foreach (char candle in candles)
        {
            Turn($"candle_{candle}", "HEAT");
        }
        for (int i = 0; i < 100; ++i)
        {
            Run(0.1);
            most = Math.Max(most, Read("candle_draw"));
        }
        Assert.InRange(before - Banks, 0.97 * energy, 1.03 * energy);
        Assert.InRange(most, 0.42e9 * candles.Length / 4, 0.45e9 * candles.Length / 4);

        // Hot, they are held with a tenth of that after 5 seconds, until they are lit.
        Run(2.5);
        Assert.InRange(Read("candle_draw"), 0.18e9 * candles.Length / 4, 0.24e9 * candles.Length / 4);
        Run(3);
        Assert.InRange(Read("candle_draw"), 0.037e9 * candles.Length / 4, 0.0371e9 * candles.Length / 4);
        foreach (char candle in candles)
        {
            Turn($"candle_{candle}", "LIGHT");
        }
        Run(0.2);
        Assert.Equal(0, Read("candle_draw"));

        // They burn on without their bus.
        Press("bank_4", "OFF");
        Run(5);
        Assert.Equal((0, CandleStage.Lit), (Read("candle_feed"), Stage('a')));
    }

    [Theory]
    [InlineData(new[] { 1, 2, 3, 4 }, 8.2)]
    [InlineData(new[] { 2, 4 }, 3.3)]
    public void HeldHotTheyLeaveTheBanksEnoughToLightTheTorch(int[] banks, double minutes)
    {
        Prepare();
        foreach (int bank in banks)
        {
            Press($"bank_{bank}", "B");
        }
        foreach (string candle in CandleNames.Candle)
        {
            Turn(candle, "HEAT");
        }
        Run(10.5);
        Assert.Equal(CandleStage.Hot, Stage('a'));
        Press("candle_b", "LIGHT");
        double seconds = 0;
        while (Stage('a') == CandleStage.Hot && seconds < 1200)
        {
            Run(1);
            ++seconds;
        }

        // Three of them, off full banks. The knob goes off, and does not stay on again.
        // What is lit burns on.
        Assert.InRange(seconds / 60, 0.9 * minutes, 1.1 * minutes);
        Assert.Equal(("OFF", CandleHold.Banks, 0), (Position("candle_a"), Hold('a'), Read("candle_draw")));
        Assert.Equal(CandleStage.Lit, Stage('b'));
        Press("candle_a", "HEAT");
        Assert.Equal(("OFF", CandleStage.Out), (Position("candle_a"), Stage('a')));
        // By the emptiest of those on their bus.
        Assert.InRange(banks.Min(b => Read($"bank_{b}_charge")), 0.9e9, 0.92e9);

        // Three banks still light the torch, whichever they are.
        Press("bank_1", "B");
        foreach (int bank in (int[])[2, 3, 4])
        {
            Press($"bank_{bank}", "A");
        }
        StartLoops(1, 2, 3, 4);
        ArmTorch();
        Press("engine_lever", "TORCH");
        Lever(1);
        Run(1);
        Assert.Equal(1, Read("torch_lit"));
    }

    [Fact]
    public void OneBankLightsAllFour()
    {
        Prepare();
        foreach (int bank in (int[])[1, 2, 3])
        {
            Press($"bank_{bank}", "OFF");
        }
        Light("abcd");
        Assert.All("abcd", c => Assert.Equal(CandleStage.Lit, Stage(c)));
    }

    [Fact]
    public void TheLeverTakesThemFromIdleToFullInThreeSeconds()
    {
        Prepare();
        Light("abcd");
        Run(1);
        Assert.InRange(Drive.Acceleration / G, 0.0245, 0.0255);
        Assert.InRange(Read("candle_flow_now"), 28, 28.5);
        // 19 minutes of the reserve, and not quite three hours of the tank.
        Assert.InRange(Read("candle_reserve_lasts") / 60, 18, 19);
        Assert.InRange(Read("candle_tank_lasts") / 3600, 2.8, 2.9);

        // The lever is the torch's until it is handed over.
        Lever(1);
        Run(4);
        Assert.InRange(Drive.Acceleration / G, 0.0245, 0.0255);
        Press("engine_lever", "CANDLES");
        Run(1.3);
        Assert.InRange(Read("candle_a_density"), 0.5, 0.58);
        Run(2);
        Assert.Equal(1, Read("candle_a_density"), 1e-9);
        Assert.InRange(Thrust, 9.26e6, 9.28e6);
        Assert.Equal(515, Read("candle_flow_now"), 1e-9);
        Assert.InRange(Read("candle_reserve_lasts"), 61, 61.5);
        Assert.Equal(Read("candle_full_g"), Read("candle_g"), 1e-3);

        double before = Read("tank_neon");
        double weight = Read("ship_mass");
        Run(10);
        Assert.Equal(before - 5150, Read("tank_neon"), 1.0);
        Assert.Equal(weight - 5150, Read("ship_mass"), 1.0);

        // Back at zero they idle.
        Lever(0);
        Run(3.2);
        Assert.Equal(0.08, Read("candle_a_density"), 1e-9);
        Assert.Equal(CandleStage.Lit, Stage('a'));
    }

    [Fact]
    public void OnlyThoseAcrossFromEachOtherAnswerTheLever()
    {
        Prepare();
        Light("abc");
        Press("engine_lever", "CANDLES");
        Lever(1);
        Run(4);
        Assert.Equal((1, 0, 1, 0), (Read("candle_a_paired"), Read("candle_b_paired"), Read("candle_c_paired"), Read("candle_d_paired")));
        Assert.Equal(1, Read("candle_c_density"), 1e-9);
        Assert.Equal(0.08, Read("candle_b_density"), 1e-9);
        Assert.InRange(Drive.Acceleration / G, 0.67, 0.69);

        // One lost idles the other.
        Press("candle_a", "OFF");
        Run(3.2);
        Assert.Equal((0, 0.08), (Read("candle_a_density"), Math.Round(Read("candle_c_density"), 9)));
    }

    [Fact]
    public void AutoKeepsThemUnderTheirLimitAndWithoutNeonTheyTrip()
    {
        Prepare();
        Light("abcd");
        Press("engine_lever", "CANDLES");

        // Halfway, where the neon is all for cooling, is the hottest there is for good.
        Lever(0.5);
        Run(400);
        Assert.InRange(Read("candle_a_kelvin"), 1950, 2000.5);
        double half = Read("candle_a_kelvin");
        Lever(1);
        Run(60);
        Assert.InRange(Read("candle_a_kelvin"), 1500, half);

        // Without any, no thrust, and at idle they last a while over the limit.
        Lever(0.5);
        Run(400);
        Lever(0);
        Run(3);
        Press("candle_neon", "OFF");
        Assert.Equal(0, Thrust);
        Run(60);
        Assert.Equal(CandleStage.Lit, Stage('a'));
        Run(20);
        Assert.Equal(("OFF", CandleStage.Out, CandleHold.Overheat), (Position("candle_a"), Stage('a'), Hold('a')));

        // It is started again as from cold, and costs as much.
        Press("candle_neon", "AUTO");
        Press("candle_a", "HEAT");
        Assert.Equal((CandleStage.Heating, CandleHold.None), (Stage('a'), Hold('a')));
        Run(10);
        Press("candle_a", "LIGHT");
        Assert.Equal(CandleStage.Lit, Stage('a'));
    }

    [Fact]
    public void AtFullWithoutNeonOneTripsInSeconds()
    {
        Prepare();
        Light("ac");
        Press("engine_lever", "CANDLES");
        Lever(0.5);
        Run(400);
        double from = Read("candle_a_kelvin");
        Lever(1);
        Press("candle_neon", "MANUAL");
        Press("candle_flow", "10");
        double seconds = 0;
        while (Stage('a') == CandleStage.Lit && seconds < 30)
        {
            Run(0.1);
            seconds += 0.1;
        }
        // Over the 5 seconds at full, since the density has yet to get there.
        Assert.InRange(from, 1950, 2000.5);
        Assert.InRange(seconds, 4, 9);
    }

    [Fact]
    public void MagnetsLetGoPutThemOutForGood()
    {
        Prepare();
        Light("ac");
        Press("candle_field", "OFF");
        Assert.Equal(("OFF", CandleStage.Out), (Position("candle_a"), Stage('a')));
        Press("candle_field", "ON");
        Run(15);
        Assert.Equal(CandleStage.Out, Stage('a'));
    }

    [Fact]
    public void TheTorchWaitsForTheLeverToComeBackToIt()
    {
        StartPower();
        StartLoops(1, 2, 3, 4);
        ArmTorch();
        Press("engine_lever", "CANDLES");
        Lever(1);
        Run(1);
        Assert.Equal((0, (double)TorchHold.Candles), (Read("torch_lit"), Read("torch_hold")));

        // Handed over while it is forward, nothing lights.
        Press("engine_lever", "TORCH");
        Run(1);
        Assert.Equal((0, (double)TorchHold.Lever), (Read("torch_lit"), Read("torch_hold")));
        Lever(0);
        Run(0.1);
        Lever(1);
        Run(1);
        Assert.Equal(1, Read("torch_lit"));
        Press("engine_lever", "CANDLES");
        Assert.Equal(0, Read("torch_lit"));
    }

    [Fact]
    public void SteppingMakesNoGarbage()
    {
        Prepare();
        Light("abcd");
        Press("engine_lever", "CANDLES");
        Lever(1);
        Run(5);
        long before = GC.GetAllocatedBytesForCurrentThread();
        Run(5);
        Assert.Equal(0, GC.GetAllocatedBytesForCurrentThread() - before);
    }

    [Fact]
    public void FilesThatMakeNoSenseAreRefused()
    {
        CandlesFile file = Built.Candles!;
        IReadOnlyList<KnobPlan> all = Built.Plan.Knobs!;
        void Refused(CandlesFile with, ShipPorts ports, IReadOnlyList<KnobPlan> knobs, string complaint) =>
            Assert.Contains(complaint, Assert.Throws<InvalidDataException>(() => CandleSystem.Check(with, ports, knobs)).Message);
        CandleSystem.Check(file, Built.Ports, all);
        Refused(file, new ShipPorts(), all, "a port \"candle\" for power");
        Refused(file with { Idle = 1 }, Built.Ports, all, "idle must be between");
        Refused(file with { Heat = file.Heat with { Trip = 1900 } }, Built.Ports, all, "trip must be over its hold");
        Refused(file, Built.Ports, [.. all.Where(k => k.Name != "candle_c")], "a knob \"candle_c\" with the positions OFF, HEAT, LIGHT");
        Refused(file, Built.Ports, [.. all.Select(k => k.Name == "candle_flow" ? k with { Positions = ["1", "much"] } : k)], "whose positions are numbers");
    }

    [Fact]
    public void WhatTheyLeaveInTheBanksComesOfTheTorchThatIsFitted()
    {
        // Two lights of 1.38 GJ, over the three banks that give 2.76 GW.
        Assert.Equal((1.38e9, 9.2e8), (Built.RelightReserve, Built.BankFloor));
        Assert.Equal((0, 0), ((Built with { Torch = null }).RelightReserve, (Built with { Torch = null }).BankFloor));
        BuiltShip smaller = Built with { Torch = Built.Torch! with { PulseEnergy = 1.5e8 } };
        Assert.Equal((7.5e8, 7.5e8), (smaller.RelightReserve, smaller.BankFloor));
    }
}

/// <summary>The same candles, with little neon left, all of it what the torch leaves them.</summary>
public class EmptyCandleTests() : VeraRubinTests(t => t with { Neon = t.Neon with { Contents = 1000 } })
{
    [Fact]
    public void TheyBurnTheReserveToTheLastAndThenOverheat()
    {
        StartPower();
        foreach ((string knob, string position) in new[] { ("candle_power", "B"), ("candle_doors", "OPEN"), ("candle_neon", "AUTO"), ("candle_field", "ON") })
        {
            Press(knob, position);
        }
        Run(6);
        foreach (string to in (string[])["HEAT", "LIGHT"])
        {
            foreach (string candle in CandleNames.Candle)
            {
                Turn(candle, to);
            }
            Run(10.5);
        }
        Assert.Equal(Read("candle_tank_lasts"), Read("candle_reserve_lasts"));
        Run(60);
        Assert.Equal((0, 0, 0), (Read("tank_neon"), Thrust, Read("candle_flow_now")));
        Run(700);
        Assert.Equal((double)CandleStage.Out, Read("candle_a_stage"));
        Press("candle_a", "HEAT");
        Run(10);
        Press("candle_a", "LIGHT");
        Assert.Equal(((double)CandleHold.Empty, "HEAT"), (Read("candle_a_hold"), Position("candle_a")));
    }
}
