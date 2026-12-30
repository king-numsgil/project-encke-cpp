using System.Runtime.CompilerServices;
using Encke.Base.Cooling;
using Encke.Base.Drive;
using Encke.Base.Ports;
using Encke.Base.Power;
using Encke.Base.Shipbuilding;
using Encke.Wire;

namespace Encke.Tests;

/// <summary>Ports that are not the game's own, on the Vera Rubin's systems: what a module of a mod's would have.</summary>
public sealed class PortTests : IDisposable
{
    private static readonly ShipId s_ship = new(1);

    private readonly string _root = Directory.CreateTempSubdirectory("encke-test-").FullName;
    private readonly BuiltShip _built;

    public PortTests() => _built = new Shipyard(Game()).Build("base:vera_rubin");

    public void Dispose() => Directory.Delete(_root, recursive: true);

    private ModContext Game([CallerFilePath] string here = "")
    {
        string folder = Path.GetFullPath(Path.Combine(Path.GetDirectoryName(here)!, "../../mods/base"));
        var files = new ContentFiles();
        files.Add("base", folder);
        files.Add("tug", _root);
        return new ModContext("base", "Encke", new Version(0, 1, 0), folder, files);
    }

    // The Vera Rubin's knobs and gauges, and those of the ports.
    private SimShip Ship(ShipPorts ports)
    {
        var signals = new ShipSignals();
        signals.Add(s_ship, _built.Plan.Knobs!, [.. PowerNames.Gauges, .. CoolingNames.Gauges, .. TankNames.Gauges, .. ports.Gauges], [], []);
        var ship = new SimShip { Knobs = signals.Knobs, Gauges = signals.Gauges };
        ship.Begin(new ShipStep { Ship = s_ship.Value });
        return ship;
    }

    private static double Read(SimShip ship, string gauge) => ship.Gauge(gauge)!.Value;
    private static void Turn(SimShip ship, string knob, string position) => ship.Turn(ship.Knob(knob)!, position);

    private static void Ticks(int count, Action tick)
    {
        for (int i = 0; i < count; ++i)
        {
            tick();
        }
    }

    [Fact]
    public void ASourceOnBusBCarriesItAndChargesItsBanks()
    {
        var ports = new ShipPorts { Power = { ["plant"] = new PowerPortFile(PowerBus.B), ["lamp"] = new PowerPortFile(Breaker: "torch_power") } };
        PowerFile low = _built.Power! with { Banks = _built.Power.Banks with { Charge = [1e9, 1e9, 1e9, 1e9] } };
        var power = new PowerSystem(low, ports.Power, 0);
        SimShip ship = Ship(ports);
        void Run(int ticks) => Ticks(ticks, () => power.Tick(ship, 0.1));

        // It counts for nothing until a bank is behind it, and the cells do not feed it.
        ship.SetGauge("plant_gives", 1e6);
        ship.SetGauge("lamp_draw", 2e5);
        Turn(ship, "battery", "ON");
        Turn(ship, "bank_2", "COOL");
        Run(130);
        Assert.Equal((0, 0, 0), (Read(ship, "power_given"), Read(ship, "plant_feed"), Read(ship, "bus_b_limit")));
        Turn(ship, "bank_2", "B");
        Run(600);
        Assert.Equal((1e6, 1e9), (Read(ship, "power_given"), Read(ship, "plant_feed")));
        Assert.Equal(Read(ship, "bank_2_charge"), Read(ship, "plant_emptiest"));

        // A megawatt, less what the bus takes: 90 kW, and the lamp's once that is put on it.
        double before = Read(ship, "bank_2_charge");
        Run(100);
        Assert.Equal(1e7 - 10 * (90e3 + 5e3), Read(ship, "bank_2_charge") - before, 1e4);
        Assert.Equal((0, 0), (Read(ship, "lamp_feed"), Read(ship, "lamp_banks")));
        Turn(ship, "torch_power", "A");
        Run(1);
        Assert.Equal(0, Read(ship, "lamp_feed"));
        Turn(ship, "torch_power", "B");
        before = Read(ship, "bank_2_charge");
        Run(100);
        Assert.Equal(1e7 - 10 * (290e3 + 5e3), Read(ship, "bank_2_charge") - before, 1e4);

        // A bank on no bus has none of it.
        Assert.True(Read(ship, "bank_1_charge") < 1e9);
    }

    [Fact]
    public void TwoThatMakeHeatShareTheLoops()
    {
        var ports = new ShipPorts { Heat = { ["big"] = new HeatPortFile(1e9), ["small"] = new HeatPortFile(1e8) } };
        CoolingSystem.AddPorts(ports);
        var cooling = new CoolingSystem(_built.Cooling!, ports.Heat);
        SimShip ship = Ship(ports);
        void Run(int ticks) => Ticks(ticks, () => cooling.Tick(ship, 0.1));

        // Live buses, for the pumps of one loop.
        ship.SetGauge("cooling_a_feed", 1e9);
        ship.SetGauge("cooling_b_feed", 1e9);
        Turn(ship, "loop_1", "HEAT");
        Run(320);
        Turn(ship, "pump_1", "ON");
        ship.SetGauge("big_makes", 3e8);
        ship.SetGauge("small_makes", 5e7);
        Run(10);

        // 350 MW of the 375 that one pump carries.
        Assert.Equal((0, 0), (Read(ship, "big_heat"), Read(ship, "small_heat")));
        Assert.Equal((3.25e8, 7.5e7), (Read(ship, "big_cooled"), Read(ship, "small_cooled")));

        // Too much for it: both are left with some, and the one that holds less trips.
        ship.SetGauge("small_makes", 2e8);
        Run(20);
        Assert.Equal((0, 1), (Read(ship, "big_trip"), Read(ship, "small_trip")));
        Assert.InRange(Read(ship, "big_heat"), 0.1, 0.3);

        // It cools by itself, and RESET lets it go on.
        ship.SetGauge("small_makes", 0);
        Run(100);
        Assert.Equal((0, 1), (Read(ship, "small_heat"), Read(ship, "small_trip")));
        Turn(ship, "cooling_reset", "RESET");
        Run(1);
        Assert.Equal(0, Read(ship, "small_trip"));
    }

    [Fact]
    public void OnlyAPortWithReserveTakesWhatIsKept()
    {
        var ports = new ShipPorts
        {
            Propellant = { ["a"] = new PropellantPortFile(Tank.Neon), ["b"] = new PropellantPortFile(Tank.Neon, Reserve: true), ["c"] = new PropellantPortFile(Tank.Pellets) },
        };
        TanksFile file = new(new TankFile(1000, 500, 100), new TankFile(100, 50));
        var tanks = new ShipTanks(file, 2000, ports.Propellant);
        SimShip ship = Ship(ports);
        tanks.Tick(ship);
        Assert.Equal((400, 500, 50, 2000), (Read(ship, "a_left"), Read(ship, "b_left"), Read(ship, "c_left"), Read(ship, "ship_mass")));

        // What it has used in all, so that what is said twice is taken once.
        ship.SetGauge("a_used", 150);
        tanks.Tick(ship);
        tanks.Tick(ship);
        Assert.Equal((350, 1850), (Read(ship, "tank_neon"), Read(ship, "ship_mass")));
        ship.SetGauge("a_used", 900);
        ship.SetGauge("c_used", 60);
        tanks.Tick(ship);
        Assert.Equal((100, 0, 100, 0), (Read(ship, "tank_neon"), Read(ship, "a_left"), Read(ship, "b_left"), Read(ship, "tank_pellets")));
        ship.SetGauge("b_used", 900);
        tanks.Tick(ship);
        Assert.Equal((0, 1450), (Read(ship, "tank_neon"), Read(ship, "ship_mass")));
    }

    [Theory]
    [InlineData("""{ "power": { "p": { "bus": "a" } } }""", "tug:modules/box.json: its port \"p\" needs power, and the ship has none")]
    [InlineData("""{ "heat": { "h": { "most_held": 1 } } }""", "its port \"h\" needs cooling, and the ship has none")]
    [InlineData("""{ "propellant": { "n": { "tank": "neon" } } }""", null)]
    [InlineData("""{ "propellant": { "n": { "tank": "coal" } } }""", "box.json")]
    public void APortNeedsTheSystemAtItsOtherEnd(string ports, string? complaint)
    {
        void Put(string file, string text)
        {
            string path = Path.Combine(_root, file);
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path, text);
        }
        Put("m.gltf", "");
        Put("ships/tug.json", """
            { "name": "Tug", "mass": 100, "luminance": 1, "models": { "m": { "file": "m.gltf", "indoors": false, "collider": "none" } },
              "slots": { "box": { "fits": "box", "at": [0, 0, 0] } },
              "tanks": { "neon": { "capacity": 10, "contents": 5 }, "pellets": { "capacity": 10, "contents": 5 } } }
            """);
        Put("modules/box.json", $$"""{ "name": "Box", "fits": "box", "mass": 1, "ports": {{ports}} }""");
        Put("loadouts/tug.json", """{ "ship": "tug:tug", "modules": { "box": "tug:box" } }""");
        BuiltShip Build() => new Shipyard(Game()).Build("tug:tug");

        if (complaint is null)
        {
            Assert.Contains("n_left", Build().Plan.Gauges!);
        }
        else
        {
            Assert.Contains(complaint, Assert.Throws<InvalidDataException>(Build).Message);
        }
    }

    [Theory]
    [InlineData("""{ "power": { "p": { "bus": "a", "breaker": "nothing" } } }""", "the breaker of its port \"p\" is \"nothing\", and there is no such knob")]
    [InlineData("""{ "power": { "p": {} } }""", "its port \"p\" names no bus, so it needs a breaker with the positions OFF, A, B, A+B, or the first three")]
    [InlineData("""{ "power": { "p": { "breaker": "battery" } } }""", "its port \"p\" names no bus")]
    [InlineData("""{ "power": { "cooling_a": { "bus": "a" } } }""","the ship has a port \"cooling_a\" for power already")]
    [InlineData("""{ "heat": { "h": { "most_held": 0 } } }""", "the most_held of its port \"h\" must be over 0")]
    public void AModulesPortsAreCheckedAgainstTheShip(string ports, string complaint)
    {
        // In place of her thrusters, which have none.
        Directory.CreateDirectory(Path.Combine(_root, "modules"));
        Directory.CreateDirectory(Path.Combine(_root, "loadouts"));
        File.WriteAllText(Path.Combine(_root, "modules/rcs.json"), $$"""{ "name": "R", "fits": "vera_rubin_rcs", "mass": 0, "ports": {{ports}} }""");
        File.WriteAllText(Path.Combine(_root, "loadouts/her.json"), """
            { "ship": "base:vera_rubin",
              "modules": { "torch": "base:vera_rubin_torch", "candles": "base:vera_rubin_candles", "rcs": "tug:rcs" } }
            """);
        Assert.Contains(complaint, Assert.Throws<InvalidDataException>(() => new Shipyard(Game()).Build("tug:her")).Message);
    }
}
