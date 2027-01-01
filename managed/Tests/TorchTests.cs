using Encke.Base.Drive;
using Encke.Base.Ports;

namespace Encke.Tests;

/// <summary>The Vera Rubin's torch: its start, what lighting it costs, its tap, and what it burns.</summary>
public class TorchTests : VeraRubinTests
{
    private const double G = 9.80665;
    private const double LightEnergy = 1.38e9;

    private TorchHold Hold => (TorchHold)Read("torch_hold");

    // Those on its bus.
    private double Banks => Read("bank_1_charge") + Read("bank_2_charge") + Read("bank_3_charge");

    // Up to where only the lever is missing.
    private void Start()
    {
        StartPower();
        StartLoops(1, 2, 3, 4);
        ArmTorch();
    }

    [Fact]
    public void ItSaysWhatItWaitsForFromLeftToRight()
    {
        Lever(1);
        Run(0.2);
        Assert.Equal(TorchHold.Power, Hold);
        Lever(0);
        StartPower();
        Assert.Equal(TorchHold.Field, Hold);
        Press("nozzle_field", "ON");
        Run(4);
        Assert.Equal(TorchHold.Field, Hold);
        Run(1);
        Assert.Equal((TorchHold.Feed, 1), (Hold, Read("torch_field")));
        Press("pellet_feed", "ON");
        Assert.Equal(TorchHold.Drivers, Hold);
        Press("drivers", "WARM");
        Run(9);
        Assert.Equal(TorchHold.Drivers, Hold);
        Run(1);
        Assert.Equal((TorchHold.Ignite, 1), (Hold, Read("torch_drivers")));
        Press("ignite", "ON");
        Assert.Equal(TorchHold.Coolant, Hold);
        StartLoops(1);
        Assert.Equal(TorchHold.None, Hold);

        // Two banks are too few, and one on the other bus is none of its, unless the
        // torch is on both: two and two will do.
        Press("bank_2", "B");
        Assert.Equal(TorchHold.Banks, Hold);
        Press("torch_power", "A+B");
        Assert.Equal((TorchHold.None, 4e9), (Hold, Read("torch_feed")));

        // The field is gone at once, and the drivers' warmth after a minute.
        Press("nozzle_field", "OFF");
        Press("drivers", "OFF");
        Run(1);
        Assert.Equal(0, Read("torch_field"));
        Assert.InRange(Read("torch_drivers"), 0.97, 0.99);
    }

    [Fact]
    public void WhatItBlowsOutIsAsItBurns()
    {
        Start();
        Assert.Equal((0, 291), (Read("torch_plume"), Read("torch_bell_kelvin")));
        Press("doping", "OFF");
        Lever(0.5);
        Run(30);
        Assert.Equal((0.5, 0), (Read("torch_plume"), Read("torch_plume_neon")));
        double half = Read("torch_bell_kelvin");

        // More neon is more orange, up to the last position of its knob.
        Press("doping", "AUTO");
        double auto = Read("torch_plume_neon");
        Assert.InRange(auto, 0.3, 0.6);
        Press("doping", "MANUAL");
        Press("doping_ratio", "800");
        Assert.Equal(1, Read("torch_plume_neon"), 1e-12);

        // Boosted it is stronger than full, and the bell hotter.
        Press("doping", "AUTO");
        Lever(1, boost: true);
        Run(30);
        Assert.Equal(1.5, Read("torch_plume"), 1e-12);
        Assert.InRange(Read("torch_bell_kelvin"), half + 100, 2200);

        // Out at once, and the bell cools for a while.
        Lever(0);
        Run(10);
        Assert.Equal(0, Read("torch_plume"));
        Assert.InRange(Read("torch_bell_kelvin"), 1400, 2000);
    }

    [Fact]
    public void TheLeverLightsItAndTheBanksPay()
    {
        Start();
        Assert.Equal(10, Read("torch_lights"));
        double before = Banks;
        Lever(1);
        Run(0.4);
        Assert.Equal((TorchStage.Lighting, 0), ((TorchStage)Read("torch_stage"), Drive.Acceleration));
        Run(0.2);
        Assert.Equal((TorchStage.Lit, 10), ((TorchStage)Read("torch_stage"), Read("torch_rate")));
        Assert.InRange(before - Banks, 0.99 * LightEnergy, 1.02 * LightEnergy);
        Assert.Equal(9, Read("torch_lights"));

        // AUTO holds 1 g.
        Assert.InRange(Read("torch_ratio"), 22, 22.5);
        Assert.Equal(1, Drive.Acceleration / G, 1e-4);
        Assert.Equal(Drive.Acceleration / G, Read("torch_full_g"), 1e-6);
        Lever(0.5);
        Run(0.1);
        Assert.Equal(5, Read("torch_rate"));
        Lever(1, boost: true);
        Run(0.1);
        Assert.Equal(1.5, Drive.Acceleration / G, 1e-4);

        // Back at zero it is out, and lighting it costs as much again.
        Lever(0);
        Run(0.1);
        Assert.Equal((0, 0), (Read("torch_lit"), Drive.Acceleration));
        before = Banks;
        Lever(0.1);
        Run(0.6);
        Assert.Equal(1, Read("torch_lit"));
        Assert.InRange(before - Banks, 0.99 * LightEnergy, 1.02 * LightEnergy);
    }

    [Fact]
    public void TheTapCarriesTheShipAndEarnsALightInAQuarterOfAMinute()
    {
        Start();
        Lever(1);
        Run(1);
        double before = Banks;
        Assert.Equal((1e8, 1e8), (Read("torch_gives"), Read("power_given")));
        Run(10);
        // But for the pumps, and what else she draws.
        Assert.InRange(Banks - before, 0.94e9, 1e9);
        Assert.Equal(0, Read("bus_a_lasts"));

        // Full banks take no more, and the one on the other bus gets none of it.
        double other = Read("bank_4_charge");
        Run(20);
        Assert.Equal(1.5e10, Banks, 1.0);
        Assert.True(Read("bank_4_charge") < other);
        Assert.Equal((0, true), (Read("bus_a_lasts"), Read("bus_b_lasts") > 0));

        // Put on that bus it burns on, and charges what is there.
        other = Read("bank_4_charge");
        Press("torch_power", "B");
        Run(1);
        Assert.Equal((1, 1e9), (Read("torch_lit"), Read("torch_feed")));
        Assert.True(Read("bank_4_charge") > other);

        // On none, it is out.
        Press("torch_power", "OFF");
        Assert.Equal((0, TorchHold.Power), (Read("torch_lit"), Hold));
    }

    [Fact]
    public void WithoutTheTapTheBanksDriveItForSecondsAndKeepTwoLights()
    {
        Start();
        Press("tap", "OFF");
        Lever(1);
        Run(3.5);
        Assert.Equal(1, Read("torch_lit"));
        Run(3);
        Assert.Equal((0, TorchHold.Tap), (Read("torch_lit"), Hold));
        Assert.InRange(Banks, 1.7 * LightEnergy, 2.1 * LightEnergy);

        // The lever comes back before it lights again.
        Press("tap", "ON");
        Run(1);
        Assert.Equal((0, TorchHold.Lever), (Read("torch_lit"), Hold));
        Lever(0);
        Run(0.1);
        Lever(1);
        Run(1);
        Assert.Equal(1, Read("torch_lit"));

        // Two banks cannot drive it at all.
        Press("bank_2", "OFF");
        Press("tap", "OFF");
        Assert.Equal((0, TorchHold.Tap), (Read("torch_lit"), Hold));
    }

    [Fact]
    public void WithoutAFieldItIsRefusedAndTheOverrideWrecksTheBell()
    {
        Start();
        Press("nozzle_field", "OFF");
        Run(1);
        Lever(1);
        Run(1);
        Assert.Equal((0, TorchHold.Field), (Read("torch_lit"), Hold));

        // An open guard is not an override yet.
        Press("field_override", "OPEN");
        Run(1);
        Assert.Equal(TorchHold.Field, Hold);
        Press("field_override", "OVERRIDE");
        Run(1);
        Assert.Equal((0, TorchHold.Bell), (Read("torch_lit"), Hold));

        // Nothing brings it back.
        Lever(0);
        Press("field_override", "GUARD");
        Press("nozzle_field", "ON");
        Run(6);
        Lever(1);
        Run(1);
        Assert.Equal((0, TorchHold.Bell), (Read("torch_lit"), Hold));
    }

    [Fact]
    public void AFieldLostWhileItBurnsPutsItOut()
    {
        Start();
        Lever(1);
        Run(1);
        Press("nozzle_field", "OFF");
        Assert.Equal((0, TorchHold.Field), (Read("torch_lit"), Hold));
        Lever(0);
        Press("nozzle_field", "ON");
        Run(5);
        Lever(1);
        Run(1);
        Assert.Equal(1, Read("torch_lit"));
    }

    [Fact]
    public void NeonIsThrustWithoutHeat()
    {
        Start();
        Press("doping", "OFF");
        Assert.InRange(Read("torch_full_g"), 0.2, 0.21);
        Press("doping", "MANUAL");
        Press("doping_ratio", "200");
        Assert.InRange(Read("torch_full_g"), 2.9, 3);

        Lever(1);
        Run(60.5);
        // 60 seconds of 81.6 g of pellets and 200 times that of neon.
        Assert.Equal(48000 - 4.896, Read("tank_pellets"), 0.05);
        Assert.Equal(293000 - 979.2, Read("tank_neon"), 10.0);
        Assert.Equal(700000 - 984.1, Read("ship_mass"), 10.0);
        Assert.Equal(Read("ship_mass"), Drive.Mass, 5.0);
        Assert.InRange(Read("torch_lasts") / 3600, 4.4, 4.5);
        double hull = Read("hull_1");
        Press("doping", "OFF");
        Run(1);
        Assert.InRange(Read("hull_1"), hull, hull + 15);
        Assert.InRange(Read("torch_lasts") / 86400, 6.7, 6.9);
    }

    [Fact]
    public void AutoTakesLessNeonAsSheGetsLighter()
    {
        Start();
        double heavy = Read("torch_ratio");

        // A quarter of an hour at the most neon there is, for some 59 t.
        Press("doping", "MANUAL");
        Press("doping_ratio", "800");
        Lever(1);
        Run(15 * 60);
        Press("doping", "AUTO");
        Run(1);
        Assert.InRange(Drive.Mass, 635000, 645000);
        Assert.Equal(1, Drive.Acceleration / G, 1e-4);
        Assert.InRange(Read("torch_ratio"), 0.8 * heavy, 0.9 * heavy);
    }

    [Fact]
    public void SteppingMakesNoGarbage()
    {
        Start();
        Lever(1);
        Run(5);
        long before = GC.GetAllocatedBytesForCurrentThread();
        Run(5);
        Assert.Equal(0, GC.GetAllocatedBytesForCurrentThread() - before);
    }

    [Fact]
    public void FilesThatMakeNoSenseAreRefused()
    {
        TorchFile file = Built.Torch!;
        TanksFile tanks = Built.Tanks!;
        ShipPorts ports = Built.Ports;
        void Refused(TorchFile with, ShipPorts by, IReadOnlyList<KnobPlan> knobs, string complaint) =>
            Assert.Contains(complaint, Assert.Throws<InvalidDataException>(() => TorchSystem.Check(with, by, knobs)).Message);
        IReadOnlyList<KnobPlan> all = Built.Plan.Knobs!;
        TorchSystem.Check(file, ports, all);
        Refused(file, new ShipPorts(), all, "a port \"torch\" for power, and one for heat");
        Refused(file, new ShipPorts { Power = { ["torch"] = ports.Power["torch"] }, Heat = { ["torch"] = ports.Heat["torch"] } }, all, "the propellant ports");
        Refused(file with { Heat = file.Heat with { PulseHeat = 0 } }, ports, all, "pulse_heat must be over 0");
        Refused(file, ports, [.. all.Where(k => k.Name != "tap")], "a knob \"tap\" with the positions OFF, ON");
        Refused(file, ports, [.. all.Select(k => k.Name == "doping_ratio" ? k with { Positions = ["1", "much"] } : k)], "whose positions are numbers");

        ShipTanks.Check(tanks, 700000);
        void RefusedTanks(TanksFile with, double mass, string complaint) =>
            Assert.Contains(complaint, Assert.Throws<InvalidDataException>(() => ShipTanks.Check(with, mass)).Message);
        RefusedTanks(tanks with { Neon = tanks.Neon with { Contents = 3e5 } }, 700000, "cannot hold its contents");
        RefusedTanks(tanks, 300000, "weighs more than the ship");
    }
}

/// <summary>The same torch, nearly out of what it burns.</summary>
public class EmptyTanksTests() : VeraRubinTests(t => new TanksFile(t.Neon with { Contents = 31500 + 6 }, t.Pellets with { Contents = 2 }))
{
    [Fact]
    public void ItGoesOutWithoutPelletsAndLeavesTheCandlesTheirNeon()
    {
        StartPower();
        StartLoops(1, 2, 3, 4);
        ArmTorch();
        Assert.Equal(1, Read("torch_full_g"), 1e-9);
        Lever(1);
        Run(12.5);
        Assert.InRange(Read("tank_pellets"), 0.95, 1.05);
        Assert.Equal((31500, 0, 1), (Read("tank_neon"), Read("torch_ratio"), Read("torch_lit")));
        Run(14);
        Assert.Equal((0, 0), (Read("tank_pellets"), Read("torch_lit")));
        Assert.Equal((double)TorchHold.Pellets, Read("torch_hold"));
        Assert.Equal(31500, Read("tank_neon"));
    }

    [Fact]
    public void ByHandTheNeonRunsOutFirstAndTheTorchBurnsOnWithout()
    {
        StartPower();
        StartLoops(1, 2, 3, 4);
        ArmTorch();
        Press("doping", "MANUAL");
        Press("doping_ratio", "10");
        double doped = Read("torch_full_g");
        Lever(1);
        Run(10);
        Assert.Equal((31500, 0, 1), (Read("tank_neon"), Read("torch_ratio"), Read("torch_lit")));
        Assert.Equal(doped / Math.Sqrt(11), Read("torch_full_g"), 1e-4);
    }
}
