using Encke.Base.Ports;

namespace Encke.Base.Drive;

/// <summary>What the torch is doing, as its gauge has it.</summary>
public enum TorchStage
{
    /// <summary>Nothing.</summary>
    Out = 0,

    /// <summary>Its first pulses, on the banks. No thrust yet.</summary>
    Lighting = 1,

    /// <summary>It burns.</summary>
    Lit = 2,
}

/// <summary>What keeps the torch from burning, as its gauge has it: the first thing to see to.</summary>
public enum TorchHold
{
    /// <summary>Nothing does.</summary>
    None = 0,

    /// <summary>It was lit without a field in the nozzle. The bell is gone, and nothing mends it yet.</summary>
    Bell = 1,

    /// <summary>It tripped on its own heat, until the cooling's RESET.</summary>
    Overheat = 2,

    /// <summary>It is on no bus, or no bank feeds the one it is on.</summary>
    Power = 3,

    /// <summary>The nozzle's field is not up.</summary>
    Field = 4,

    /// <summary>The pellet feed is off.</summary>
    Feed = 5,

    /// <summary>There are no pellets left.</summary>
    Pellets = 6,

    /// <summary>The drivers are not warm.</summary>
    Drivers = 7,

    /// <summary>IGNITE is off.</summary>
    Ignite = 8,

    /// <summary>It burned without the tap, and the banks could not go on driving it.</summary>
    Tap = 9,

    /// <summary>It went out under thrust. The lever has to come back to zero before it lights again.</summary>
    Lever = 10,

    /// <summary>No coolant flows.</summary>
    Coolant = 11,

    /// <summary>Too few banks feed its bus to give what the drivers take at once.</summary>
    Banks = 12,

    /// <summary>Those banks do not hold enough to light it.</summary>
    Charge = 13,

    /// <summary>The lever works the candles (<see cref="CandleNames.Lever"/>).</summary>
    Candles = 14,
}

/// <summary>
/// The knobs that a ship with a torch has, the gauges that its
/// <see cref="TorchSystem"/> sets, and the ports that it is connected by.
/// </summary>
public static class TorchNames
{
    /// <summary>Its port to a bus, <c>torch</c>: the drivers draw on it, and the tap gives.</summary>
    public static readonly PowerGauges PowerPort = new("torch");

    /// <summary>Its port into the cooling, <c>torch</c>.</summary>
    public static readonly HeatGauges HeatPort = new("torch");

    /// <summary>Its port from the neon tank, <c>torch_neon</c>.</summary>
    public static readonly PropellantGauges NeonPort = new("torch_neon");

    /// <summary>Its port from the pellets' tanks, <c>torch_pellets</c>.</summary>
    public static readonly PropellantGauges PelletsPort = new("torch_pellets");

    /// <summary>The knob that puts the Vera Rubin's torch on a bus, the breaker of its <see cref="PowerPort"/>, which the power panel shows.</summary>
    public const string Breaker = "torch_power";

    /// <summary>The knob for the nozzle's field, which keeps the plasma off the bell.</summary>
    public const string Field = "nozzle_field";

    /// <summary>The knob for the pellet feed.</summary>
    public const string Feed = "pellet_feed";

    /// <summary>The knob that warms the drivers and keeps them so.</summary>
    public const string Drivers = "drivers";

    /// <summary>The knob that arms it: while this is on, the lever lights the torch.</summary>
    public const string Ignite = "ignite";

    /// <summary>The knob for the tap, which feeds the drivers and the ship from the torch's own plasma.</summary>
    public const string Tap = "tap";

    /// <summary>
    /// The knob that lets it light without a field, behind a guard: from
    /// <c>GUARD</c> to <c>OPEN</c>, and only then to <c>OVERRIDE</c>.
    /// </summary>
    public const string Override = "field_override";

    /// <summary>The knob for neon: <c>OFF</c>, <c>AUTO</c>, which holds the full lever at the same g as she gets lighter, and <c>MANUAL</c>.</summary>
    public const string Doping = "doping";

    /// <summary>The knob for the ratio of <c>MANUAL</c>. Its positions are the kilograms of neon to one of pellets.</summary>
    public const string DopingRatio = "doping_ratio";

    /// <summary>Its <see cref="TorchStage"/>.</summary>
    public const string Stage = "torch_stage";

    /// <summary>Its <see cref="TorchHold"/>.</summary>
    public const string Hold = "torch_hold";

    /// <summary>How far up the nozzle's field is, 0 to 1.</summary>
    public const string FieldUp = "torch_field";

    /// <summary>How warm the drivers are, 0 to 1.</summary>
    public const string DriversWarm = "torch_drivers";

    /// <summary>The neon it takes, in kilograms to one of pellets.</summary>
    public const string Ratio = "torch_ratio";

    /// <summary>What the lever gives when full, without boost, in g and with the ship as heavy as it is.</summary>
    public const string FullG = "torch_full_g";

    /// <summary>How long until the first tank is empty, in seconds: at the rate it burns at, or with the lever full while it is out.</summary>
    public const string Lasts = "torch_lasts";

    /// <summary>How many times the banks behind it could light it.</summary>
    public const string Lights = "torch_lights";

    /// <summary>What its bus must be able to give for it to light, in watts.</summary>
    public const string StartPower = "torch_start";

    /// <summary>1 while it burns, or 0.</summary>
    public const string Lit = "torch_lit";

    /// <summary>The pulses a second that it burns at.</summary>
    public const string Rate = "torch_rate";

    /// <summary>The pulses a second that the ship's cooling could keep up with, by the pumps that run.</summary>
    public const string CooledRate = "torch_cooled_rate";

    /// <summary>How strong what it blows out is: 0, to 1 at the full rate without boost, and over that with.</summary>
    public const string Plume = "torch_plume";

    /// <summary>How orange that is, 0 on pellets alone to 1 with the most neon that can be set by hand.</summary>
    public const string PlumeNeon = "torch_plume_neon";

    /// <summary>How hot its bell is, in kelvin.</summary>
    public const string BellKelvin = "torch_bell_kelvin";

    /// <summary>Every gauge, for the ship's plan, but for those of its ports.</summary>
    public static IReadOnlyList<string> Gauges { get; } =
        [Stage, Hold, FieldUp, DriversWarm, Ratio, FullG, Lasts, Lights, StartPower, Lit, Rate, CooledRate, Plume, PlumeNeon, BellKelvin];

    /// <summary>What each knob must be able to do, in order. <see cref="DopingRatio"/> has numbers of the module's own.</summary>
    internal static IEnumerable<(string Name, string[] Positions)> Knobs =>
    [
        (Field, ["OFF", "ON"]), (Feed, ["OFF", "ON"]), (Drivers, ["OFF", "WARM"]), (Ignite, ["OFF", "ON"]), (Tap, ["OFF", "ON"]),
        (Override, ["GUARD", "OPEN", "OVERRIDE"]), (Doping, ["OFF", "AUTO", "MANUAL"]),
    ];
}
