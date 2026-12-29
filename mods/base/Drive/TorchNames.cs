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

    /// <summary>Its breaker is open, or no bank feeds bus A.</summary>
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

    /// <summary>Too few banks feed bus A to give what the drivers take at once.</summary>
    Banks = 12,

    /// <summary>Those banks do not hold enough to light it.</summary>
    Charge = 13,

    /// <summary>The lever works the candles (<see cref="CandleNames.Lever"/>).</summary>
    Candles = 14,
}

/// <summary>
/// The knobs that a ship with a torch has, and the gauges that its
/// <see cref="TorchSystem"/> sets, but for those that the other systems read, which are
/// among <see cref="Power.PowerNames"/>.
/// </summary>
public static class TorchNames
{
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

    /// <summary>What the ship weighs now, in kilograms.</summary>
    public const string ShipMass = "ship_mass";

    /// <summary>The neon aboard, in kilograms.</summary>
    public const string Neon = "tank_neon";

    /// <summary>What its tank holds, in kilograms.</summary>
    public const string NeonFull = "tank_neon_full";

    /// <summary>What the torch leaves of it, in kilograms.</summary>
    public const string NeonReserve = "tank_neon_reserve";

    /// <summary>The pellets aboard, in kilograms.</summary>
    public const string Pellets = "tank_pellets";

    /// <summary>What their tanks hold, in kilograms.</summary>
    public const string PelletsFull = "tank_pellets_full";

    /// <summary>Every gauge, for the ship's plan.</summary>
    public static IReadOnlyList<string> Gauges { get; } =
    [
        Stage, Hold, FieldUp, DriversWarm, Ratio, FullG, Lasts, Lights, ShipMass, Neon, NeonFull, NeonReserve, Pellets, PelletsFull,
    ];

    /// <summary>What each knob must be able to do, in order. <see cref="DopingRatio"/> has numbers of the ship's own.</summary>
    internal static IEnumerable<(string Name, string[] Positions)> Knobs =>
    [
        (Field, ["OFF", "ON"]), (Feed, ["OFF", "ON"]), (Drivers, ["OFF", "WARM"]), (Ignite, ["OFF", "ON"]), (Tap, ["OFF", "ON"]),
        (Override, ["GUARD", "OPEN", "OVERRIDE"]), (Doping, ["OFF", "AUTO", "MANUAL"]),
    ];
}
