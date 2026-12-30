namespace Encke.Base.Power;

/// <summary>Why a breaker tripped, as its gauge has it. It stays so until RESET.</summary>
public enum Trip
{
    /// <summary>It has not.</summary>
    None = 0,

    /// <summary>The bank was switched on before its leads were cold. They would have warmed the coil until it quenched.</summary>
    HotLeads = 1,

    /// <summary>The bank has nothing left.</summary>
    Empty = 2,

    /// <summary>The cells were asked for more than they give.</summary>
    Overload = 3,
}

/// <summary>
/// The knobs that a ship with power has, and the gauges that its
/// <see cref="PowerSystem"/> sets. In fields, so that a page that asks for them every
/// frame makes no strings.
/// </summary>
public static class PowerNames
{
    /// <summary>How many banks there are.</summary>
    public const int Banks = 4;

    /// <summary>Bus A and bus B. Nothing joins them: each has what is put on it.</summary>
    public const int Buses = 2;

    /// <summary>The position, of any knob that puts something on a bus, for bus A.</summary>
    public const string BusA = "A";

    /// <summary>The position, of any knob that puts something on a bus, for bus B.</summary>
    public const string BusB = "B";

    /// <summary>The position, of a knob that can put something on both buses, for both.</summary>
    public const string BothBuses = "A+B";

    /// <summary>The positions of a knob that puts something on one bus or the other, in order.</summary>
    public static IReadOnlyList<string> Selector { get; } = ["OFF", BusA, BusB];

    /// <summary>
    /// The positions of a knob that puts a load on either bus or on both, in order: the
    /// first bit of a position's number is for bus A, and the second for bus B.
    /// </summary>
    public static IReadOnlyList<string> Connector { get; } = [.. Selector, BothBuses];

    /// <summary>Whether a knob puts what it is for on a bus.</summary>
    /// <param name="knob">One with the positions of <see cref="Selector"/> or <see cref="Connector"/>, or a bank's.</param>
    /// <param name="bus">0 for bus A, 1 for bus B.</param>
    public static bool IsOnBus(Knob knob, int bus) => knob.Position switch
    {
        BusA => bus == 0,
        BusB => bus == 1,
        BothBuses => true,
        _ => false,
    };

    /// <summary>The knob that connects the battery, which lights the panels to start by and cools the banks' leads until a bank is on a bus.</summary>
    public const string Battery = "battery";

    /// <summary>The knob that clears every trip, and springs back.</summary>
    public const string Reset = "power_reset";

    /// <summary>A knob for each bank: <c>OFF</c>, <see cref="BankCools"/>, and the bus it feeds.</summary>
    public static readonly string[] Bank = ["bank_1", "bank_2", "bank_3", "bank_4"];

    /// <summary>The position of a bank's knob that cools its leads, so that it can go on a bus.</summary>
    public const string BankCools = "COOL";

    /// <summary>A knob for each of the two sets of avionics: the bus it is on. Either is enough.</summary>
    public static readonly string[] Avionics = ["avionics_1", "avionics_2"];

    /// <summary>What is in the cells, 0 to 1.</summary>
    public const string CellsCharge = "cells_charge";

    /// <summary>The battery's <see cref="Trip"/>.</summary>
    public const string CellsTrip = "cells_trip";

    /// <summary>How long the cells last at what they give, in seconds, or 0 while they give nothing.</summary>
    public const string CellsLasts = "cells_lasts";

    /// <summary>What the ship takes, in watts: both buses, what the battery gives, and the banks' own cryocoolers, which run off the banks whether those are on or not.</summary>
    public const string Draw = "power_draw";

    /// <summary>What is in the banks over the relight reserve, in joules.</summary>
    public const string Usable = "power_usable";

    /// <summary>How long the banks on each bus last as things are, in seconds, until they are empty. 0 while they lose nothing, and for a dead bus.</summary>
    public static readonly string[] BusLasts = ["bus_a_lasts", "bus_b_lasts"];

    /// <summary>1 while either set of avionics runs, or 0. The displays, the domes and the seats' controls ask it.</summary>
    public const string AvionicsLive = "avionics_live";

    /// <summary>What is in each bank, in joules.</summary>
    public static readonly string[] BankCharge = ["bank_1_charge", "bank_2_charge", "bank_3_charge", "bank_4_charge"];

    /// <summary>What a full bank holds, in joules.</summary>
    public const string BankCapacity = "bank_capacity";

    /// <summary>How warm each bank's leads are, in kelvin.</summary>
    public static readonly string[] BankLeads = ["bank_1_leads", "bank_2_leads", "bank_3_leads", "bank_4_leads"];

    /// <summary>1 while each bank's leads are cold enough to switch it on, or 0.</summary>
    public static readonly string[] BankReady = ["bank_1_ready", "bank_2_ready", "bank_3_ready", "bank_4_ready"];

    /// <summary>Each bank's <see cref="Trip"/>.</summary>
    public static readonly string[] BankTrip = ["bank_1_trip", "bank_2_trip", "bank_3_trip", "bank_4_trip"];

    /// <summary>The most each bus can give at once, in watts, from the banks on it: 0 while it is dead.</summary>
    public static readonly string[] BusLimit = ["bus_a_limit", "bus_b_limit"];

    /// <summary>What every port gives the buses together, in watts, such as the torch's tap.</summary>
    public const string Given = "power_given";

    /// <summary>Every gauge, for the ship's plan. Those of what is connected to the buses are the <see cref="Ports.PowerGauges"/> of each port.</summary>
    public static IReadOnlyList<string> Gauges { get; } =
    [
        CellsCharge, CellsTrip, CellsLasts, Draw, Usable, AvionicsLive, BankCapacity, Given,
        .. BusLasts, .. BusLimit, .. BankCharge, .. BankLeads, .. BankReady, .. BankTrip,
    ];

    /// <summary>What each knob must be able to do, in order.</summary>
    internal static IEnumerable<(string Name, string[] Positions)> Knobs =>
    [
        (Battery, ["OFF", "ON"]), (Reset, ["OFF", "RESET"]),
        .. Bank.Select(n => (n, new[] { "OFF", BankCools, BusA, BusB })), .. Avionics.Select(n => (n, Selector.ToArray())),
    ];
}
