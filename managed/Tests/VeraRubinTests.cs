using System.Runtime.CompilerServices;
using System.Text.Json;
using Encke.Base.Drive;
using Encke.Base.Flight;
using Encke.Base.Power;
using Encke.Base.Shipbuilding;
using Encke.Base.World;
using Encke.Wire;

namespace Encke.Tests;

/// <summary>For the tests of the Vera Rubin's systems: all of them together, from her own files, with her knobs turned as from her panels.</summary>
public abstract class VeraRubinTests
{
    private static readonly ShipId s_ship = new(1);

    private FlyingShip _systems;
    private SimShip _ship;
    private FlightControls _controls = FlightControls.Centred(assist: true);
    private ulong _step;

    /// <param name="tanks">What to have in her tanks, or null for what her file says.</param>
    protected VeraRubinTests(Func<TanksFile, TanksFile>? tanks = null)
    {
        Built = Build();
        Built = Built with { Tanks = tanks?.Invoke(Built.Tanks!) ?? Built.Tanks };
        var signals = new ShipSignals();
        signals.Add(s_ship, Built.Plan.Knobs!, Built.Plan.Gauges!, [], [], Built.Plan.Glows, Built.Plan.Moves, Built.Plan.Plumes);
        _ship = new SimShip { Knobs = signals.Knobs, Gauges = signals.Gauges };
        _ship.Begin(new ShipStep { Ship = s_ship.Value });
        _systems = new FlyingShip(Built);
    }

    protected BuiltShip Built { get; }

    /// <summary>What the torch and the candles gave over the last step.</summary>
    protected MainDrive Drive { get; private set; }

    /// <summary>What that pushes with, in newtons.</summary>
    protected double Thrust => Drive.Acceleration * Drive.Mass;

    private static BuiltShip Build([CallerFilePath] string here = "")
    {
        string folder = Path.GetFullPath(Path.Combine(Path.GetDirectoryName(here)!, "../../mods/base"));
        var files = new ContentFiles();
        files.Add("base", folder);
        return new Shipyard(new ModContext("base", "Encke", new Version(0, 1, 0), folder, files)).Build("base:vera_rubin");
    }

    protected string Position(string knob) => _ship.Knob(knob)!.Position;
    protected double Read(string gauge) => _ship.Gauge(gauge)!.Value;

    protected void Steps(int steps)
    {
        for (int i = 0; i < steps; ++i)
        {
            if (SystemClock.Ticks(_step++))
            {
                _systems.Tick(_ship, 0.1);
            }
            Drive = _systems.Step(_ship, in _controls, 1.0 / 60)!.Value;
        }
    }

    protected void Run(double seconds) => Steps((int)Math.Round(seconds * 60));

    protected void Turn(string knob, string position) => _ship.Turn(_ship.Knob(knob)!, position);

    protected void Press(string knob, string position)
    {
        Turn(knob, position);
        Run(0.2);
    }

    protected void Lever(double thrust, bool boost = false) => _controls = _controls with { Thrust = thrust, Boost = boost };

    /// <summary>Every knob and gauge of hers, with nothing rounded.</summary>
    protected string[] Readings() =>
    [
        .. Built.Plan.Knobs!.Select(k => $"{k.Name} {Position(k.Name)}"),
        .. Built.Plan.Gauges!.Select(g => $"{g} {Read(g):R}"),
    ];

    /// <summary>Saves her, forgets her, and loads her from the file's text, which <paramref name="edit"/> may change.</summary>
    protected void Reload(Func<string, string>? edit = null)
    {
        var ship = new ShipDocument(s_ship.Value, "base", 1, true, null, default, Quat.Identity, default, default,
            Built.Plan.Knobs!.ToDictionary(k => k.Name, k => Position(k.Name)), Built.Plan.Gauges!.ToDictionary(g => g, Read), [], [], []);
        var game = new SaveDocument(SaveJson.Format, "test", DateTime.UtcNow, "space", _step, 0, [], 1, [ship], []);
        _systems.Save(new SaveWriter("base", game), s_ship);
        string text = JsonSerializer.Serialize(game, SaveJson.Options);
        game = JsonSerializer.Deserialize<SaveDocument>(edit?.Invoke(text) ?? text, SaveJson.Options)!;

        SavedShip saved = new SavedGame("base", new ModLog("base"), game).Ships[0];
        var world = new SimWorld("space", game);
        world.RestoreShip(saved, Built.Plan);
        _ship = new SimShip { Knobs = world.Bus.Sim.Knobs, Gauges = world.Bus.Sim.Gauges };
        _ship.Begin(new ShipStep { Ship = s_ship.Value });
        _systems = new FlyingShip(Built);
        _systems.Restore(saved);
    }

    /// <summary>Banks 1 to 3 and the torch on bus A, and bank 4 on bus B, for that half of the pumps.</summary>
    protected void StartPower()
    {
        Press("battery", "ON");
        Press("bank_1", "COOL");
        Run(13);
        Press("bank_1", "A");
        foreach (string bank in (string[])["bank_2", "bank_3", "bank_4"])
        {
            Press(bank, "COOL");
        }
        Run(13);
        Press("bank_2", "A");
        Press("bank_3", "A");
        Press("bank_4", "B");
        Press("torch_power", "A");
    }

    protected void StartLoops(params int[] pumps)
    {
        Press("loop_1", "HEAT");
        Press("loop_2", "HEAT");
        Run(32);
        foreach (int pump in pumps)
        {
            Press($"pump_{pump}", "ON");
        }
    }

    /// <summary>The torch's own start, up to where the lever lights it.</summary>
    protected void ArmTorch()
    {
        Press("nozzle_field", "ON");
        Press("pellet_feed", "ON");
        Press("drivers", "WARM");
        Run(10);
        Press("ignite", "ON");
        Press("tap", "ON");
    }
}
