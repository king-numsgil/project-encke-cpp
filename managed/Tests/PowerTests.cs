using System.Runtime.CompilerServices;
using Encke.Base.Power;
using Encke.Base.Shipbuilding;
using Encke.Wire;

namespace Encke.Tests;

/// <summary>The Vera Rubin's power, from her own file, with her knobs turned as from her panel.</summary>
public class PowerTests
{
    private static readonly ShipId s_ship = new(1);

    private readonly PowerSystem _power;
    private readonly PowerFile _file;
    private readonly SimShip _ship;

    public PowerTests()
    {
        BuiltShip built = Build();
        _file = built.Power!;
        (_power, _ship) = Start(_file, built.Plan);
    }

    private static BuiltShip Build([CallerFilePath] string here = "")
    {
        string folder = Path.GetFullPath(Path.Combine(Path.GetDirectoryName(here)!, "../../mods/base"));
        var files = new ContentFiles();
        files.Add("base", folder);
        return new Shipyard(new ModContext("base", "Encke", new Version(0, 1, 0), folder, files)).Build("base:vera_rubin");
    }

    private static (PowerSystem Power, SimShip Ship) Start(PowerFile file, ShipPlan plan)
    {
        var signals = new ShipSignals();
        signals.Add(s_ship, plan.Knobs!, plan.Gauges!, [], []);
        var ship = new SimShip { Knobs = signals.Knobs, Gauges = signals.Gauges };
        ship.Begin(new ShipStep { Ship = s_ship.Value });
        return (new PowerSystem(file), ship);
    }

    private void Turn(string knob, string position) => _ship.Turn(_ship.Knob(knob)!, position);
    private string Position(string knob) => _ship.Knob(knob)!.Position;
    private double Read(string gauge) => _ship.Gauge(gauge)!.Value;
    private Supply SupplyOf(int bus) => (Supply)Read(PowerNames.BusSupply[bus]);
    private Trip BankTrip(int bank) => (Trip)Read(PowerNames.BankTrip[bank - 1]);
    private Trip BusTrip(int bus) => (Trip)Read(PowerNames.BusTrip[bus]);

    private void Run(double seconds)
    {
        for (int i = 0; i < (int)Math.Round(seconds * 60); ++i)
        {
            _power.Step(_ship, 1.0 / 60);
        }
    }

    private void Press(string knob, string position)
    {
        Turn(knob, position);
        Run(0.1);
    }

    // Up to bank 1 on bus A.
    private void StartSideA()
    {
        Press("battery", "ON");
        Press("bus_a", "ON");
        Press("bank_1", "PRE");
        Run(13);
        Press("bank_1", "ON");
    }

    [Fact]
    public void SheStartsInOrder()
    {
        Run(1);
        Assert.Equal((Supply.None, Supply.None), (SupplyOf(0), SupplyOf(1)));
        Press("battery", "ON");
        Assert.Equal(Supply.None, SupplyOf(0));
        Press("bus_a", "ON");
        Assert.Equal(Supply.Cells, SupplyOf(0));
        Assert.Equal(3000, Read("power_draw"));

        // Twelve seconds or so, and no less than ten.
        Press("bank_1", "PRE");
        Run(10);
        Assert.Equal(0, Read("bank_1_ready"));
        Run(3);
        Assert.Equal(1, Read("bank_1_ready"));
        Press("bank_1", "ON");
        Assert.Equal((Supply.Banks, Supply.None), (SupplyOf(0), SupplyOf(1)));
        Assert.Equal(0, Read("avionics_live"));
        Press("avionics_a", "ON");
        Assert.Equal(1, Read("avionics_live"));

        // The other side likewise.
        Press("bus_b", "ON");
        Press("bank_2", "PRE");
        Run(13);
        Press("bank_2", "ON");
        Press("avionics_b", "ON");
        Run(60);
        Assert.Equal((Supply.Banks, Supply.Banks), (SupplyOf(0), SupplyOf(1)));
        Assert.Equal(200000, Read("power_draw"));
        Assert.Equal(1, Read("cells_charge"));
        Assert.InRange(Read("power_lasts") / 3600, 23, 24);
        Assert.All(PowerNames.BankTrip.Concat(PowerNames.BusTrip), g => Assert.Equal(0, Read(g)));
    }

    [Fact]
    public void ABankWithWarmLeadsTripsUntilReset()
    {
        Press("battery", "ON");
        Press("bus_a", "ON");
        Press("bank_1", "ON");
        Assert.Equal(("OFF", Trip.HotLeads), (Position("bank_1"), BankTrip(1)));

        // It stays off, whatever is asked of it.
        Press("bank_1", "PRE");
        Assert.Equal("OFF", Position("bank_1"));
        Press("power_reset", "RESET");
        Assert.Equal(("OFF", Trip.None), (Position("power_reset"), BankTrip(1)));

        // Too soon is the same mistake.
        Press("bank_1", "PRE");
        Run(5);
        Press("bank_1", "ON");
        Assert.Equal(Trip.HotLeads, BankTrip(1));
    }

    [Fact]
    public void TheCellsFeedOneBusAndLittleElse()
    {
        Press("battery", "ON");
        Press("bus_a", "ON");
        Press("bank_1", "PRE");
        Press("bank_3", "PRE");
        Assert.Equal(Supply.Cells, SupplyOf(0));

        // The second bus browns out both.
        Press("bus_b", "ON");
        Assert.Equal((Trip.Overload, Trip.Overload), (BusTrip(0), BusTrip(1)));
        Assert.Equal(("OFF", "OFF"), (Position("bus_a"), Position("bus_b")));
        Assert.Equal((Supply.None, Supply.None), (SupplyOf(0), SupplyOf(1)));

        // So do avionics.
        Press("power_reset", "RESET");
        Press("bank_1", "OFF");
        Press("bank_3", "OFF");
        Press("bus_a", "ON");
        Press("avionics_a", "ON");
        Assert.Equal(Trip.Overload, BusTrip(0));
        Assert.Equal(0, Read("avionics_live"));
    }

    [Fact]
    public void WhatTheBanksFeedKnowsNothingOfABrownOut()
    {
        StartSideA();
        Press("avionics_a", "ON");
        Press("avionics_b", "ON");
        Press("bus_b", "ON");
        Assert.Equal((Supply.Banks, Supply.None), (SupplyOf(0), SupplyOf(1)));
        Assert.Equal((Trip.None, Trip.Overload), (BusTrip(0), BusTrip(1)));
        Assert.Equal(1, Read("avionics_live"));
    }

    [Fact]
    public void TheTieLetsOneBankFeedBothBuses()
    {
        StartSideA();
        double before = Read("bank_1_charge");
        Press("bus_tie", "SHUT");
        Assert.Equal((Supply.Banks, Supply.Banks), (SupplyOf(0), SupplyOf(1)));
        Press("avionics_b", "ON");
        Assert.Equal(1, Read("avionics_live"));
        Run(100);
        Assert.InRange(before - Read("bank_1_charge"), 100 * 190e3, 101 * 200e3);

        // The others spend only what keeps them cold.
        Assert.InRange(5e9 - Read("bank_2_charge"), 5000 * 110, 5000 * 120);

        Press("bus_tie", "OPEN");
        Assert.Equal(Supply.None, SupplyOf(1));
    }

    [Fact]
    public void TheTorchHasWhatTheBanksBehindBusAGive()
    {
        // Nothing of the cells, though its breaker is shut.
        Press("battery", "ON");
        Press("bus_a", "ON");
        Press("torch_power", "ON");
        _ship.SetGauge("torch_draw", 1e6);
        Run(1);
        Assert.Equal((Supply.Cells, 0), (SupplyOf(0), Read("torch_feed")));

        Press("bank_1", "PRE");
        Press("bank_3", "PRE");
        Run(13);
        Press("bank_1", "ON");
        Press("bank_3", "ON");
        Assert.Equal((2e9, 0, 2e9), (Read("bus_a_limit"), Read("bus_b_limit"), Read("torch_feed")));
        Assert.Equal(Read("bank_1_charge") + Read("bank_3_charge"), Read("torch_banks"));
        Assert.InRange(Read("power_draw"), 1.09e6, 1.1e6);

        // A third, over the tie.
        Press("bus_tie", "SHUT");
        Press("bus_b", "ON");
        Press("bank_2", "PRE");
        Run(13);
        Press("bank_2", "ON");
        Assert.Equal((3e9, 3e9, 3e9), (Read("bus_a_limit"), Read("bus_b_limit"), Read("torch_feed")));
        Press("torch_power", "OFF");
        Assert.Equal((0, 0), (Read("torch_feed"), Read("torch_banks")));
    }

    [Fact]
    public void TheTapFillsTheBanksOnBusA()
    {
        BuiltShip built = Build();
        PowerFile low = _file with { Banks = _file.Banks with { Charge = [4.999e9, 1e9, 1e9, 1e9] } };
        (PowerSystem power, SimShip ship) = Start(low, built.Plan);
        void Go(string knob, string position, double seconds)
        {
            ship.Turn(ship.Knob(knob)!, position);
            for (int i = 0; i < (int)Math.Round(seconds * 60); ++i)
            {
                power.Step(ship, 1.0 / 60);
            }
        }
        double Charge(int bank) => ship.Gauge($"bank_{bank}_charge")!.Value;
        Go("battery", "ON", 0.1);
        Go("bus_a", "ON", 0.1);
        Go("bank_1", "PRE", 0.1);
        Go("bank_3", "PRE", 13);
        Go("bank_1", "ON", 0.1);
        Go("bank_3", "ON", 0.1);
        Go("torch_power", "ON", 0.1);
        double before = Charge(3);
        ship.SetGauge("torch_tap", 1e8);
        Go("bus_b", "ON", 10);

        // The first is soon full, and stays so, and the other gets the rest. Those on
        // bus B get nothing while the tie is open.
        Assert.Equal(5e9, Charge(1), 1.0);
        Assert.InRange(Charge(3) - before, 9.9e8, 1e9);
        Assert.True(Charge(2) < 1e9);
        Assert.InRange(ship.Gauge("power_lasts")!.Value, 0, 0);
        Go("bank_2", "PRE", 13);
        Go("bank_2", "ON", 0.1);
        before = Charge(2);
        Go("bus_tie", "SHUT", 10);
        Assert.InRange(Charge(2) - before, 4.5e8, 5.5e8);
    }

    [Fact]
    public void SpentCellsLetGoAndComeBack()
    {
        Press("battery", "ON");
        Press("bus_a", "ON");
        Run(26.9 * 60);
        Assert.Equal(Supply.Cells, SupplyOf(0));
        Run(12);
        Assert.Equal(Supply.None, SupplyOf(0));

        // A ring brings them back far enough for a bus, in under a minute, and
        // to start by.
        Run(60);
        Assert.Equal(Supply.Cells, SupplyOf(0));
        Press("bank_1", "PRE");
        Run(13);
        Press("bank_1", "ON");
        Assert.Equal(Supply.Banks, SupplyOf(0));
    }

    [Fact]
    public void AnEmptyBankTrips()
    {
        BuiltShip built = Build();
        PowerFile nearly = _file with { Banks = _file.Banks with { Charge = [1.2e6, 5e9, 5e9, 5e9] } };
        (PowerSystem power, SimShip ship) = Start(nearly, built.Plan);
        void Go(string knob, string position, int steps)
        {
            ship.Turn(ship.Knob(knob)!, position);
            for (int i = 0; i < steps; ++i)
            {
                power.Step(ship, 1.0 / 60);
            }
        }
        Go("battery", "ON", 6);
        Go("bus_a", "ON", 6);
        Go("bank_1", "PRE", 780);
        Go("bank_1", "ON", 1200);
        Assert.Equal((double)Trip.Empty, ship.Gauge("bank_1_trip")!.Value);
        Assert.Equal("OFF", ship.Knob("bank_1")!.Position);
        Assert.Equal((double)Supply.Cells, ship.Gauge("bus_a_supply")!.Value);
    }

    [Fact]
    public void AKnobCountsAtOnceAndTheRestTenTimesASecond()
    {
        Run(1);
        _power.Step(_ship, 1.0 / 60);
        Turn("battery", "ON");
        Turn("bus_a", "ON");
        _power.Step(_ship, 1.0 / 60);
        Assert.Equal(Supply.Cells, SupplyOf(0));

        double charge = Read("cells_charge");
        Run(5 / 60.0);
        Assert.Equal(charge, Read("cells_charge"));
        Run(1 / 60.0);
        Assert.Equal(charge - 300 / 5.4e6, Read("cells_charge"), 1e-12);
    }

    [Fact]
    public void SteppingMakesNoGarbage()
    {
        StartSideA();
        Run(5);
        long before = GC.GetAllocatedBytesForCurrentThread();
        Run(5);
        Assert.Equal(0, GC.GetAllocatedBytesForCurrentThread() - before);
    }

    [Fact]
    public void AFileThatMakesNoSenseIsRefused()
    {
        IReadOnlyList<KnobPlan> knobs = Build().Plan.Knobs!;
        PowerSystem.Check(_file, knobs);
        void Refused(PowerFile file, IReadOnlyList<KnobPlan> with, string complaint) =>
            Assert.Contains(complaint, Assert.Throws<InvalidDataException>(() => PowerSystem.Check(file, with)).Message);
        Refused(_file with { Banks = _file.Banks with { Charge = [1, 2, 3] } }, knobs, "4 numbers");
        Refused(_file with { Leads = _file.Leads with { Ready = 300 } }, knobs, "the leads'");
        Refused(_file, [.. knobs.Where(k => k.Name != "bus_tie")], "a knob \"bus_tie\" with the positions OPEN, SHUT");
    }
}
