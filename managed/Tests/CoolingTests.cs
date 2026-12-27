using System.Runtime.CompilerServices;
using Encke.Base.Cooling;
using Encke.Base.Flight;
using Encke.Base.Power;
using Encke.Base.Shipbuilding;
using Encke.Wire;

namespace Encke.Tests;

/// <summary>The Vera Rubin's cooling, from her own file, with her power on and her torch burning as the lever says.</summary>
public class CoolingTests
{
    private static readonly ShipId s_ship = new(1);

    private readonly BuiltShip _built;
    private readonly PowerSystem _power;
    private readonly CoolingSystem _cooling;
    private readonly SimShip _ship;
    private FlightControls _controls = FlightControls.Centred(assist: true);

    public CoolingTests()
    {
        _built = Build();
        var signals = new ShipSignals();
        signals.Add(s_ship, _built.Plan.Knobs!, _built.Plan.Gauges!, [], [], _built.Plan.Glows);
        _ship = new SimShip { Knobs = signals.Knobs, Gauges = signals.Gauges };
        _ship.Begin(new ShipStep { Ship = s_ship.Value });
        _power = new PowerSystem(_built.Power!);
        _cooling = new CoolingSystem(_built.Cooling!);

        // All four banks, tied.
        foreach (string knob in (string[])["battery", "bus_a"])
        {
            Press(knob, "ON");
        }
        Press("bank_1", "PRE");
        Run(13);
        Press("bank_1", "ON");
        Press("bus_tie", "SHUT");
        Press("bus_b", "ON");
        foreach (string bank in (string[])["bank_2", "bank_3", "bank_4"])
        {
            Press(bank, "PRE");
        }
        Run(13);
        foreach (string bank in (string[])["bank_2", "bank_3", "bank_4", "torch_power"])
        {
            Press(bank, "ON");
        }
    }

    private static BuiltShip Build([CallerFilePath] string here = "")
    {
        string folder = Path.GetFullPath(Path.Combine(Path.GetDirectoryName(here)!, "../../mods/base"));
        var files = new ContentFiles();
        files.Add("base", folder);
        return new Shipyard(new ModContext("base", "Encke", new Version(0, 1, 0), folder, files)).Build("base:vera_rubin");
    }

    private string Position(string knob) => _ship.Knob(knob)!.Position;
    private double Read(string gauge) => _ship.Gauge(gauge)!.Value;

    private void Run(double seconds)
    {
        for (int i = 0; i < (int)Math.Round(seconds * 60); ++i)
        {
            _power.Step(_ship, 1.0 / 60);
            _cooling.Step(_ship, 1.0 / 60);
            Torch.Limit(_ship, in _controls);
        }
    }

    private void Press(string knob, string position)
    {
        _ship.Turn(_ship.Knob(knob)!, position);
        Run(0.2);
    }

    private void Lever(double thrust, bool boost = false) => _controls = _controls with { Thrust = thrust, Boost = boost };

    private void StartLoops(params int[] pumps)
    {
        Press("loop_1", "HEAT");
        Press("loop_2", "HEAT");
        Run(32);
        foreach (int pump in pumps)
        {
            Press($"pump_{pump}", "ON");
        }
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

        // It stays out until RESET, and by then the loops have taken its heat.
        Run(10);
        Assert.Equal((0, 0), (Read("torch_heat"), Read("torch_lit")));
        Lever(1);
        Press("cooling_reset", "RESET");
        Assert.Equal((0, 1), (Read("torch_trip"), Read("torch_lit")));
    }

    [Fact]
    public void WithABusLostSheStillCruisesAndWithALoopLostAtHalf()
    {
        StartLoops(1, 2, 3, 4);
        Lever(1);
        Run(60);
        Press("bus_tie", "OPEN");
        Press("bus_b", "OFF");
        Run(60);
        Assert.Equal((0, 0, 1), (Read("pump_2_draw"), Read("torch_heat"), Read("torch_lit")));

        // One loop: its half of the hull settles at the limit at some 5 Hz, and the
        // other cools.
        Press("bus_b", "ON");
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
            _ship.Turn(_ship.Knob($"pump_{pump}")!, "OFF");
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
    public void TheCellsAreNoMatchForAHeater()
    {
        foreach (int bank in (int[])[1, 2, 3, 4])
        {
            Press($"bank_{bank}", "OFF");
        }
        Press("loop_1", "HEAT");
        Assert.Equal(("OFF", (double)Trip.Overload), (Position("bus_a"), Read("bus_a_trip")));
        Assert.Equal(0, Read("bus_a_cooling"));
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
        CoolingFile file = _built.Cooling!;
        IReadOnlyList<KnobPlan> knobs = _built.Plan.Knobs!;
        void Refused(CoolingFile with, IReadOnlyList<KnobPlan> on, string complaint) =>
            Assert.Contains(complaint, Assert.Throws<InvalidDataException>(() => CoolingSystem.Check(with, on)).Message);
        Refused(file with { Pumps = file.Pumps with { Two = 1 } }, knobs, "two no less");
        Refused(file with { Hull = file.Hull with { Danger = 1900 } }, knobs, "the hull's danger");
        Refused(file, [.. knobs.Where(k => k.Name != "loop_2")], "a knob \"loop_2\" with the positions OFF, HEAT");
    }
}
