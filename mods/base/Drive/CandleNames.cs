using Encke.Base.Ports;

namespace Encke.Base.Drive;

/// <summary>What a candle is doing, as its gauge has it.</summary>
public enum CandleStage
{
    /// <summary>Nothing.</summary>
    Out = 0,

    /// <summary>Its heaters bring it up to idle density, on the banks.</summary>
    Heating = 1,

    /// <summary>It is there, kept on the banks for as long as they last, with the doors open or shut.</summary>
    Hot = 2,

    /// <summary>It burns, and feeds itself.</summary>
    Lit = 3,
}

/// <summary>
/// What keeps a candle from its next step, as its gauge has it: the first thing to see to.
/// The doors and the neon are only in the way of lighting one that is hot.
/// </summary>
public enum CandleHold
{
    /// <summary>Nothing does.</summary>
    None = 0,

    /// <summary>It got too hot and went out, until it is started again.</summary>
    Overheat = 1,

    /// <summary>The candles are on no bus, or no bank feeds the one they are on.</summary>
    Power = 2,

    /// <summary>The tail doors are not open.</summary>
    Doors = 3,

    /// <summary>The neon is off.</summary>
    Neon = 4,

    /// <summary>There is no neon left.</summary>
    Empty = 5,

    /// <summary>The magnets have not been checked.</summary>
    Field = 6,

    /// <summary>A bank on their bus is down to what the torch needs to be lit again.</summary>
    Banks = 7,
}

/// <summary>
/// The knobs that a ship with candles has, the gauges that its
/// <see cref="CandleSystem"/> sets, and the ports that they are connected by.
/// </summary>
public static class CandleNames
{
    /// <summary>Their port to a bus, <c>candle</c>.</summary>
    public static readonly PowerGauges PowerPort = new("candle");

    /// <summary>Their port from the neon tank, <c>candle_neon</c>.</summary>
    public static readonly PropellantGauges NeonPort = new("candle_neon");

    /// <summary>The knob that puts the Vera Rubin's candles on a bus, the breaker of their <see cref="PowerPort"/>, which the power panel shows.</summary>
    public const string Breaker = "candle_power";

    /// <summary>
    /// How many there are, A to D around the ship. Each is across from the one two
    /// after it, or two before.
    /// </summary>
    public const int Count = 4;

    /// <summary>The knob that says which engine the lever works: <c>TORCH</c> or <c>CANDLES</c>.</summary>
    public const string Lever = "engine_lever";

    /// <summary>The knob for the tail doors under all four. They do not shut on a candle that is lit.</summary>
    public const string Doors = "candle_doors";

    /// <summary>The knob for neon: <c>OFF</c>, <c>AUTO</c>, which gives what the thrust and the cooling take, and <c>MANUAL</c>.</summary>
    public const string Neon = "candle_neon";

    /// <summary>The knob for the flow of <c>MANUAL</c>. Its positions are kilograms a second for all four.</summary>
    public const string Flow = "candle_flow";

    /// <summary>The knob for the magnets, which are always charged: this checks them, and they must be on to burn.</summary>
    public const string Field = "candle_field";

    /// <summary>
    /// A knob for each candle: <c>OFF</c>, <c>HEAT</c>, which brings it to idle density on
    /// the banks and keeps it there, and <c>LIGHT</c>, which opens its fuel once it is. Back
    /// from that to <c>HEAT</c>, it goes out and is kept hot.
    /// </summary>
    public static readonly string[] Candle = ["candle_a", "candle_b", "candle_c", "candle_d"];

    /// <summary>How far open the tail doors are, 0 to 1.</summary>
    public const string DoorsOpen = "candle_doors_open";

    /// <summary>How far the check of the magnets is, 0 to 1.</summary>
    public const string FieldChecked = "candle_field_checked";

    /// <summary>Each candle's <see cref="CandleStage"/>.</summary>
    public static readonly string[] Stage = ["candle_a_stage", "candle_b_stage", "candle_c_stage", "candle_d_stage"];

    /// <summary>Each candle's <see cref="CandleHold"/>.</summary>
    public static readonly string[] Hold = ["candle_a_hold", "candle_b_hold", "candle_c_hold", "candle_d_hold"];

    /// <summary>1 while the lever may work a candle, which takes the one across from it to be lit too, or 0.</summary>
    public static readonly string[] Paired = ["candle_a_paired", "candle_b_paired", "candle_c_paired", "candle_d_paired"];

    /// <summary>How dense each candle's plasma is, 0 to 1.</summary>
    public static readonly string[] Density = ["candle_a_density", "candle_b_density", "candle_c_density", "candle_d_density"];

    /// <summary>How hot each candle's structure is, in kelvin.</summary>
    public static readonly string[] Kelvin = ["candle_a_kelvin", "candle_b_kelvin", "candle_c_kelvin", "candle_d_kelvin"];

    /// <summary>How strong what each candle blows out is, 0 to 1: its density while it is lit, and else 0.</summary>
    public static readonly string[] Plume = ["candle_a_plume", "candle_b_plume", "candle_c_plume", "candle_d_plume"];

    /// <summary>How much of that one's colour is neon's: 1, and 0 without neon, when it is bare plasma.</summary>
    public const string PlumeNeon = "candle_neon_colour";

    /// <summary>What <c>AUTO</c> keeps them under, in kelvin.</summary>
    public const string HoldKelvin = "candle_hold_kelvin";

    /// <summary>Where one goes out by itself, in kelvin.</summary>
    public const string TripKelvin = "candle_trip_kelvin";

    /// <summary>The neon they take, in kilograms a second.</summary>
    public const string FlowNow = "candle_flow_now";

    /// <summary>What they push with, in g and with the ship as heavy as it is.</summary>
    public const string ThrustG = "candle_g";

    /// <summary>What the full lever gives, likewise: with those it works, or with all four while it works none.</summary>
    public const string FullG = "candle_full_g";

    /// <summary>How long the whole tank lasts at what they take, in seconds, or 0 while they take nothing.</summary>
    public const string TankLasts = "candle_tank_lasts";

    /// <summary>How long what the torch leaves them would last, or what there still is of it, likewise.</summary>
    public const string ReserveLasts = "candle_reserve_lasts";

    /// <summary>Every gauge, for the ship's plan.</summary>
    public static IReadOnlyList<string> Gauges { get; } =
    [
        DoorsOpen, FieldChecked, PlumeNeon, HoldKelvin, TripKelvin, FlowNow, ThrustG, FullG, TankLasts, ReserveLasts,
        .. Stage, .. Hold, .. Paired, .. Density, .. Kelvin, .. Plume,
    ];

    /// <summary>What each knob must be able to do, in order. <see cref="Flow"/> has numbers of the module's own.</summary>
    internal static IEnumerable<(string Name, string[] Positions)> Knobs =>
    [
        (Lever, ["TORCH", "CANDLES"]), (Doors, ["SHUT", "OPEN"]), (Neon, ["OFF", "AUTO", "MANUAL"]), (Field, ["OFF", "ON"]),
        .. Candle.Select(n => (n, new[] { "OFF", "HEAT", "LIGHT" })),
    ];
}
