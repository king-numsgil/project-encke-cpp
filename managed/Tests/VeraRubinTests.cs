using System.Runtime.CompilerServices;
using Encke.Base.Cooling;
using Encke.Base.Drive;
using Encke.Base.Flight;
using Encke.Base.Power;
using Encke.Base.Shipbuilding;
using Encke.Wire;

namespace Encke.Tests;

/// <summary>For the tests of the Vera Rubin's systems: all of them together, from her own files, with her knobs turned as from her panels.</summary>
public abstract class VeraRubinTests
{
    private static readonly ShipId s_ship = new(1);

    private readonly PowerSystem _power;
    private readonly CoolingSystem _cooling;
    private readonly TorchSystem _torch;
    private readonly CandleSystem _candles;
    private readonly SimShip _ship;
    private FlightControls _controls = FlightControls.Centred(assist: true);
    private ulong _step;

    /// <param name="tanks">What to have in her tanks, or null for what her file says.</param>
    protected VeraRubinTests(Func<TanksFile, TanksFile>? tanks = null)
    {
        Built = Build();
        var signals = new ShipSignals();
        signals.Add(s_ship, Built.Plan.Knobs!, Built.Plan.Gauges!, [], [], Built.Plan.Glows);
        _ship = new SimShip { Knobs = signals.Knobs, Gauges = signals.Gauges };
        _ship.Begin(new ShipStep { Ship = s_ship.Value });
        _power = new PowerSystem(Built.Power!);
        _cooling = new CoolingSystem(Built.Cooling!);
        var both = new ShipTanks(tanks?.Invoke(Built.Tanks!) ?? Built.Tanks!, Built.Plan.Mass);
        _torch = new TorchSystem(Built.Torch!, both);
        _candles = new CandleSystem(Built.Candles!, both);
    }

    protected BuiltShip Built { get; }

    /// <summary>What the torch gave over the last step.</summary>
    protected MainDrive Drive { get; private set; }

    /// <summary>What the candles pushed with over the last step, in newtons.</summary>
    protected double Candles { get; private set; }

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
                _power.Tick(_ship, 0.1);
                _cooling.Tick(_ship, 0.1);
                _candles.Tick(_ship, 0.1);
                _torch.Tick(_ship, 0.1);
            }
            Drive = _torch.Step(_ship, in _controls, 1.0 / 60);
            Candles = _candles.Step(_ship, in _controls, 1.0 / 60);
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

    /// <summary>All four banks, tied, and the torch's breaker.</summary>
    protected void StartPower()
    {
        Press("battery", "ON");
        Press("bus_a", "ON");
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
