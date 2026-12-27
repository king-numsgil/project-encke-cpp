namespace Encke.Base.Cooling;

/// <summary>
/// The knobs that a ship with cooling has, and the gauges that its
/// <see cref="CoolingSystem"/> sets.
/// </summary>
public static class CoolingNames
{
    /// <summary>How many loops there are. Each heats two opposite quarters of the hull.</summary>
    public const int Loops = 2;

    /// <summary>How many pumps: 1 and 2 on loop 1, 3 and 4 on loop 2, the odd ones on bus A and the even ones on bus B.</summary>
    public const int Pumps = 4;

    /// <summary>How many of those are on each loop.</summary>
    public const int PumpsPerLoop = Pumps / Loops;

    /// <summary>A knob for each loop's heater. Loop 1's is on bus A and loop 2's on bus B.</summary>
    public static readonly string[] Heater = ["loop_1", "loop_2"];

    /// <summary>A knob for each pump.</summary>
    public static readonly string[] Pump = ["pump_1", "pump_2", "pump_3", "pump_4"];

    /// <summary>The knob that clears every trip, the torch's too, and springs back.</summary>
    public const string Reset = "cooling_reset";

    /// <summary>How hot each loop's lithium is, in kelvin.</summary>
    public static readonly string[] Lithium = ["loop_1_lithium", "loop_2_lithium"];

    /// <summary>1 while each loop's lithium is molten, or 0.</summary>
    public static readonly string[] Molten = ["loop_1_molten", "loop_2_molten"];

    /// <summary>The heat that each loop takes from the torch to the hull, in watts.</summary>
    public static readonly string[] Carries = ["loop_1_carries", "loop_2_carries"];

    /// <summary>The most that each could with the pumps that run, in watts.</summary>
    public static readonly string[] Most = ["loop_1_most", "loop_2_most"];

    /// <summary>What each pump draws, in watts: 0 while it stands still.</summary>
    public static readonly string[] PumpDraw = ["pump_1_draw", "pump_2_draw", "pump_3_draw", "pump_4_draw"];

    /// <summary>1 for each pump that tripped on frozen lithium, until RESET, or 0.</summary>
    public static readonly string[] PumpTrip = ["pump_1_trip", "pump_2_trip", "pump_3_trip", "pump_4_trip"];

    /// <summary>How hot each loop's half of the hull is, in kelvin.</summary>
    public static readonly string[] Hull = ["hull_1", "hull_2"];

    /// <summary>The hottest the hull may be for good, in kelvin.</summary>
    public const string HullLimit = "hull_limit";

    /// <summary>What the hull is in danger over, in kelvin.</summary>
    public const string HullDanger = "hull_danger";

    /// <summary>The pulses a second that the torch burns at.</summary>
    public const string TorchRate = "torch_rate";

    /// <summary>The pulses a second that the loops could keep up with, by the pumps that run.</summary>
    public const string CooledRate = "torch_cooled_rate";

    /// <summary>How much heat the torch holds that the loops have not taken, 0 to 1. At 1 it trips.</summary>
    public const string TorchHeat = "torch_heat";

    /// <summary>1 once the torch tripped on that, until RESET, or 0.</summary>
    public const string TorchTrip = "torch_trip";

    /// <summary>Every gauge, for the ship's plan.</summary>
    public static IReadOnlyList<string> Gauges { get; } =
    [
        HullLimit, HullDanger, TorchRate, CooledRate, TorchHeat, TorchTrip,
        .. Lithium, .. Molten, .. Carries, .. Most, .. PumpDraw, .. PumpTrip, .. Hull,
    ];

    /// <summary>What each knob must be able to do, in order.</summary>
    internal static IEnumerable<(string Name, string[] Positions)> Knobs =>
    [
        (Reset, ["OFF", "RESET"]), .. Heater.Select(n => (n, new[] { "OFF", "HEAT" })), .. Pump.Select(n => (n, new[] { "OFF", "ON" })),
    ];
}
