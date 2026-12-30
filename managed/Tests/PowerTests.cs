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
        (_power, _ship) = Start(_file, built);
    }

    private static BuiltShip Build([CallerFilePath] string here = "")
    {
        string folder = Path.GetFullPath(Path.Combine(Path.GetDirectoryName(here)!, "../../mods/base"));
        var files = new ContentFiles();
        files.Add("base", folder);
        return new Shipyard(new ModContext("base", "Encke", new Version(0, 1, 0), folder, files)).Build("base:vera_rubin");
    }

    private static (PowerSystem Power, SimShip Ship) Start(PowerFile file, BuiltShip built)
    {
        var signals = new ShipSignals();
        signals.Add(s_ship, built.Plan.Knobs!, built.Plan.Gauges!, [], []);
        var ship = new SimShip { Knobs = signals.Knobs, Gauges = signals.Gauges };
        ship.Begin(new ShipStep { Ship = s_ship.Value });
        return (new PowerSystem(file, built.Ports.Power, built.RelightReserve), ship);
    }

    private void Turn(string knob, string position) => _ship.Turn(_ship.Knob(knob)!, position);
    private string Position(string knob) => _ship.Knob(knob)!.Position;
    private double Read(string gauge) => _ship.Gauge(gauge)!.Value;
    private bool Live(int bus) => Read(PowerNames.BusLimit[bus]) > 0;
    private Trip BankTrip(int bank) => (Trip)Read(PowerNames.BankTrip[bank - 1]);
    private Trip CellsTrip => (Trip)Read(PowerNames.CellsTrip);

    private void Run(double seconds)
    {
        for (int i = 0; i < (int)Math.Round(seconds * 10); ++i)
        {
            _power.Tick(_ship, 0.1);
        }
    }

    private void Press(string knob, string position)
    {
        Turn(knob, position);
        Run(0.1);
    }

    // Up to bank 1 on bus A.
    private void StartBusA()
    {
        Press("battery", "ON");
        Press("bank_1", "COOL");
        Run(13);
        Press("bank_1", "A");
    }

    [Fact]
    public void SheStartsInOrder()
    {
        // Nothing cools the leads without the battery.
        Press("bank_1", "COOL");
        Run(1);
        Assert.Equal((291, 0), (Read("bank_1_leads"), Read("cells_lasts")));
        Press("bank_1", "OFF");
        Press("battery", "ON");
        Assert.Equal((false, false), (Live(0), Live(1)));
        // 20 kW of it is the banks' cryocoolers, which are always on.
        Assert.Equal(23000, Read("power_draw"));
        Assert.InRange(Read("cells_lasts") / 60, 26.9, 27);

        // Twelve seconds or so, and no less than ten.
        Press("bank_1", "COOL");
        Run(10);
        Assert.Equal(0, Read("bank_1_ready"));
        Run(3);
        Assert.Equal(1, Read("bank_1_ready"));
        Press("bank_1", "A");
        Assert.Equal((true, false, 0), (Live(0), Live(1), Read("cells_lasts")));
        Assert.Equal(0, Read("avionics_live"));
        Press("avionics_1", "A");
        Assert.Equal(1, Read("avionics_live"));

        // The other bus, with a bank that cools off the first.
        Press("bank_2", "COOL");
        Run(13);
        Press("bank_2", "B");
        Press("avionics_2", "B");
        Run(60);
        Assert.Equal((true, true), (Live(0), Live(1)));
        Assert.Equal(220000, Read("power_draw"));
        Assert.Equal(1, Read("cells_charge"));
        // A bank on each, with 100 kW to carry and its own cold.
        Assert.Equal(Read("bank_1_charge") / 105e3, Read("bus_a_lasts"), 1e-3);
        Assert.Equal(Read("bank_2_charge") / 105e3, Read("bus_b_lasts"), 1e-3);
        Assert.All([.. PowerNames.BankTrip, PowerNames.CellsTrip], g => Assert.Equal(0, Read(g)));
    }

    [Fact]
    public void EitherBusCanBeTheFirst()
    {
        Press("battery", "ON");
        Press("bank_3", "COOL");
        Run(13);
        Press("bank_3", "B");
        Press("avionics_1", "B");
        Assert.Equal((false, true, 1), (Live(0), Live(1), Read("avionics_live")));
    }

    [Fact]
    public void ABankWithWarmLeadsTripsUntilReset()
    {
        Press("battery", "ON");
        Press("bank_1", "A");
        Assert.Equal(("OFF", Trip.HotLeads), (Position("bank_1"), BankTrip(1)));

        // It stays off, whatever is asked of it.
        Press("bank_1", "COOL");
        Assert.Equal("OFF", Position("bank_1"));
        Press("power_reset", "RESET");
        Assert.Equal(("OFF", Trip.None), (Position("power_reset"), BankTrip(1)));

        // Too soon is the same mistake.
        Press("bank_1", "COOL");
        Run(5);
        Press("bank_1", "B");
        Assert.Equal(Trip.HotLeads, BankTrip(1));
    }

    [Fact]
    public void TheBatteryCoolsTwoBanksAndFeedsNoBus()
    {
        Press("battery", "ON");
        Press("avionics_1", "A");
        Press("bank_1", "COOL");
        Press("bank_3", "COOL");
        Assert.Equal((Trip.None, 25000, 0), (CellsTrip, Read("power_draw"), Read("avionics_live")));

        // A third is too much, and it lets go of them all until RESET.
        Press("bank_2", "COOL");
        Assert.Equal((Trip.Overload, "OFF", "OFF", "OFF"), (CellsTrip, Position("bank_1"), Position("bank_2"), Position("bank_3")));
        Press("bank_1", "COOL");
        Assert.Equal(("OFF", 0), (Position("bank_1"), Read("cells_lasts")));
        Press("power_reset", "RESET");
        Press("bank_1", "COOL");
        Run(13);
        Assert.Equal((Trip.None, "COOL", 1), (CellsTrip, Position("bank_1"), Read("bank_1_ready")));

        // Off a bank there is enough for all.
        Press("bank_1", "A");
        foreach (int bank in (int[])[2, 3, 4])
        {
            Press($"bank_{bank}", "COOL");
        }
        Run(13);
        Assert.Equal((Trip.None, 1, 1, 1), (CellsTrip, Read("bank_2_ready"), Read("bank_3_ready"), Read("bank_4_ready")));

        // Without that, all three are the battery's again.
        Press("bank_1", "OFF");
        Assert.Equal((Trip.Overload, "OFF"), (CellsTrip, Position("bank_4")));
    }

    [Fact]
    public void ABankGoesOverToTheOtherBusWithAllItFeeds()
    {
        StartBusA();
        Press("avionics_1", "A");
        Run(60);
        double before = Read("bank_1_charge");
        Run(100);
        Assert.Equal(100 * 105e3, before - Read("bank_1_charge"), 1e3);

        // The others spend only what keeps them cold.
        Assert.InRange(5e9 - Read("bank_2_charge"), 5000 * 170, 5000 * 180);

        // Its leads are cold enough for B at once. What it leaves on A is dark.
        Press("bank_1", "B");
        Assert.Equal((Trip.None, false, true), (BankTrip(1), Live(0), Live(1)));
        Assert.Equal((Trip.None, 0), (CellsTrip, Read("avionics_live")));
        Press("avionics_1", "B");
        Assert.Equal(1, Read("avionics_live"));
    }

    [Fact]
    public void TheTorchHasWhatTheBanksOnItsBusGive()
    {
        // Nothing of the battery.
        Press("battery", "ON");
        Press("torch_power", "A");
        _ship.SetGauge("torch_draw", 1e6);
        Run(1);
        Assert.Equal((0, 23000), (Read("torch_feed"), Read("power_draw")));

        Press("bank_1", "COOL");
        Press("bank_3", "COOL");
        Run(13);
        Press("bank_1", "A");
        Press("bank_3", "A");
        Assert.Equal((2e9, 0, 2e9), (Read("bus_a_limit"), Read("bus_b_limit"), Read("torch_feed")));
        Assert.Equal(Read("bank_1_charge") + Read("bank_3_charge"), Read("torch_banks"));
        Assert.InRange(Read("power_draw"), 1.11e6, 1.12e6);

        // A third, which on the other bus is no help.
        Press("bank_2", "COOL");
        Run(13);
        Press("bank_2", "B");
        Assert.Equal((2e9, 1e9, 2e9), (Read("bus_a_limit"), Read("bus_b_limit"), Read("torch_feed")));
        Press("bank_2", "A");
        Assert.Equal((3e9, 0, 3e9), (Read("bus_a_limit"), Read("bus_b_limit"), Read("torch_feed")));

        // It goes with the torch, not the bus.
        Press("torch_power", "B");
        Assert.Equal((0, 0), (Read("torch_feed"), Read("torch_banks")));
        foreach (int bank in (int[])[1, 2, 3])
        {
            Press($"bank_{bank}", "B");
        }
        Assert.Equal(3e9, Read("torch_feed"));
        Press("torch_power", "OFF");
        Assert.Equal((0, 0), (Read("torch_feed"), Read("torch_banks")));
    }

    [Fact]
    public void TheTapFillsTheBanksOnItsBus()
    {
        BuiltShip built = Build();
        PowerFile low = _file with { Banks = _file.Banks with { Charge = [4.999e9, 1e9, 1e9, 1e9] } };
        (PowerSystem power, SimShip ship) = Start(low, built);
        void Go(string knob, string position, double seconds)
        {
            ship.Turn(ship.Knob(knob)!, position);
            for (int i = 0; i < (int)Math.Round(seconds * 10); ++i)
            {
                power.Tick(ship, 0.1);
            }
        }
        double Charge(int bank) => ship.Gauge($"bank_{bank}_charge")!.Value;
        Go("battery", "ON", 0.1);
        Go("bank_1", "COOL", 0.1);
        Go("bank_3", "COOL", 13);
        Go("bank_1", "A", 0.1);
        Go("bank_3", "A", 0.1);
        Go("torch_power", "A", 0.1);
        double before = Charge(3);
        ship.SetGauge("torch_gives", 1e8);
        Go("bank_2", "COOL", 10);

        // The first is soon full, and stays so, and the other gets the rest. One on no
        // bus gets nothing.
        Assert.Equal(5e9, Charge(1), 1.0);
        Assert.InRange(Charge(3) - before, 9.9e8, 1e9);
        Assert.True(Charge(2) < 1e9);
        Assert.Equal(0, ship.Gauge("bus_a_lasts")!.Value);

        // Nor does one on the other bus, which runs down by itself.
        Go("bank_2", "COOL", 3);
        Go("bank_2", "B", 1);
        Assert.True(Charge(2) < 1e9);
        Assert.Equal((0, true), (ship.Gauge("bus_a_lasts")!.Value, ship.Gauge("bus_b_lasts")!.Value > 0));

        // On both, the tap gives to each by its banks: a third of it to that one.
        before = Charge(2);
        Go("torch_power", "A+B", 10);
        Assert.InRange(Charge(2) - before, 3.3e8, 3.34e8);
        Assert.Equal((0, 0), (ship.Gauge("bus_a_lasts")!.Value, ship.Gauge("bus_b_lasts")!.Value));
    }

    [Fact]
    public void ALoadOnBothBusesTakesFromEachByItsBanksAndJoinsNothing()
    {
        StartBusA();
        foreach (int bank in (int[])[2, 3])
        {
            Press($"bank_{bank}", "COOL");
        }
        Run(13);
        Press("bank_2", "A");
        Press("torch_power", "A+B");
        _ship.SetGauge("torch_draw", 3e8);
        Run(1);

        // While the other is dead, one bus gives it all.
        Assert.Equal((2e9, 0), (Read("torch_feed"), Read("bus_b_limit")));
        Press("bank_3", "B");
        Assert.Equal((3e9, 2e9, 1e9), (Read("torch_feed"), Read("bus_a_limit"), Read("bus_b_limit")));
        Assert.Equal(Read("bank_1_charge") + Read("bank_2_charge") + Read("bank_3_charge"), Read("torch_banks"));

        // A hundred megawatts from each of the three, and from bus B nothing else of A's.
        double[] before = [Read("bank_1_charge"), Read("bank_2_charge"), Read("bank_3_charge")];
        Run(10);
        for (int i = 0; i < before.Length; ++i)
        {
            Assert.InRange(before[i] - Read($"bank_{i + 1}_charge"), 1e9, 1.002e9);
        }
        Press("bank_3", "OFF");
        Assert.Equal((false, 2e9), (Live(1), Read("torch_feed")));
    }

    [Fact]
    public void SpentCellsLetGoAndComeBack()
    {
        Press("battery", "ON");
        Run(26.9 * 60);
        Assert.True(Read("cells_lasts") > 0);
        Run(12);
        Assert.Equal(0, Read("cells_lasts"));

        // A ring brings them back far enough to start by, in under a minute.
        Run(60);
        Assert.True(Read("cells_lasts") > 0);
        Press("bank_1", "COOL");
        Run(13);
        Press("bank_1", "A");
        Assert.True(Live(0));
    }

    [Fact]
    public void AnEmptyBankTrips()
    {
        BuiltShip built = Build();
        PowerFile nearly = _file with { Banks = _file.Banks with { Charge = [1.2e6, 5e9, 5e9, 5e9] } };
        (PowerSystem power, SimShip ship) = Start(nearly, built);
        void Go(string knob, string position, int ticks)
        {
            ship.Turn(ship.Knob(knob)!, position);
            for (int i = 0; i < ticks; ++i)
            {
                power.Tick(ship, 0.1);
            }
        }
        Go("battery", "ON", 1);
        Go("bank_1", "COOL", 130);
        Go("bank_1", "A", 200);
        Assert.Equal((double)Trip.Empty, ship.Gauge("bank_1_trip")!.Value);
        Assert.Equal("OFF", ship.Knob("bank_1")!.Position);
        // The battery is back at work.
        Assert.Equal((0, true), (ship.Gauge("bus_a_limit")!.Value, ship.Gauge("cells_lasts")!.Value > 0));
    }

    [Fact]
    public void SteppingMakesNoGarbage()
    {
        StartBusA();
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
        Refused(_file, [.. knobs.Where(k => k.Name != "avionics_1")], "a knob \"avionics_1\" with the positions OFF, A, B");
    }
}
