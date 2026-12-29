namespace Encke.Base.Power;

/// <summary>What feeds a bus, as its gauge has it.</summary>
public enum Supply
{
    /// <summary>Nothing: it is dead.</summary>
    None = 0,

    /// <summary>The emergency battery.</summary>
    Cells = 1,

    /// <summary>One bank or more.</summary>
    Banks = 2,
}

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
    /// <summary>How many banks there are. The odd ones are on bus A and the even ones on bus B.</summary>
    public const int Banks = 4;

    /// <summary>Bus A and bus B.</summary>
    public const int Buses = 2;

    /// <summary>The knob that connects the cells.</summary>
    public const string Battery = "battery";

    /// <summary>The knob that joins the two buses.</summary>
    public const string Tie = "bus_tie";

    /// <summary>The knob that clears every trip, and springs back.</summary>
    public const string Reset = "power_reset";

    /// <summary>A knob for each bank: <c>OFF</c>, <c>PRE</c>, which cools its leads, and <c>ON</c>.</summary>
    public static readonly string[] Bank = ["bank_1", "bank_2", "bank_3", "bank_4"];

    /// <summary>A knob for each bus: whether its banks and the cells feed it.</summary>
    public static readonly string[] Bus = ["bus_a", "bus_b"];

    /// <summary>A knob for each side's avionics.</summary>
    public static readonly string[] Avionics = ["avionics_a", "avionics_b"];

    /// <summary>The knob that connects the torch's drivers to bus A.</summary>
    public const string Torch = "torch_power";

    /// <summary>The knob that connects the candles to bus B.</summary>
    public const string Candles = "candle_power";

    /// <summary>What is in the cells, 0 to 1.</summary>
    public const string CellsCharge = "cells_charge";

    /// <summary>What the ship takes, in watts: both buses, and the banks' own cryocoolers, which run off the banks whether those are on or not.</summary>
    public const string Draw = "power_draw";

    /// <summary>What is in the banks over the relight reserve, in joules.</summary>
    public const string Usable = "power_usable";

    /// <summary>How long that lasts as things are, in seconds: the dark clock. 0 while the banks lose nothing.</summary>
    public const string Lasts = "power_lasts";

    /// <summary>1 while either side's avionics run, or 0. The displays, the domes and the seats' controls ask it.</summary>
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

    /// <summary>Each bus's <see cref="Supply"/>.</summary>
    public static readonly string[] BusSupply = ["bus_a_supply", "bus_b_supply"];

    /// <summary>Each bus's <see cref="Trip"/>.</summary>
    public static readonly string[] BusTrip = ["bus_a_trip", "bus_b_trip"];

    /// <summary>The most each bus can give at once, in watts, from whatever feeds it.</summary>
    public static readonly string[] BusLimit = ["bus_a_limit", "bus_b_limit"];

    /// <summary>
    /// What the cooling takes from each bus, in watts, which
    /// <see cref="Cooling.CoolingSystem"/> sets, and leaves at 0 on a ship without one.
    /// </summary>
    public static readonly string[] BusCooling = ["bus_a_cooling", "bus_b_cooling"];

    /// <summary>What the torch has on bus A, in watts: the bus's limit while its breaker is shut and banks feed that, or 0.</summary>
    public const string TorchFeed = "torch_feed";

    /// <summary>What is in the banks that do, all together, in joules, or 0.</summary>
    public const string TorchBanks = "torch_banks";

    // The rest of the torch's are set by Drive.TorchSystem, for the power and the
    // cooling to go by, and stay 0 on a ship without one.

    /// <summary>What <see cref="TorchFeed"/> must be for the torch to light, in watts.</summary>
    public const string TorchStart = "torch_start";

    /// <summary>1 while the torch burns, or 0.</summary>
    public const string TorchLit = "torch_lit";

    /// <summary>The pulses a second that it burns at.</summary>
    public const string TorchRate = "torch_rate";

    /// <summary>What it takes from bus A, in watts.</summary>
    public const string TorchDraw = "torch_draw";

    /// <summary>What its tap gives bus A, in watts, over what its own drivers take.</summary>
    public const string TorchTap = "torch_tap";

    /// <summary>What the candles have on bus B, in watts: the bus's limit while their breaker is shut and banks feed that, or 0.</summary>
    public const string CandleFeed = "candle_feed";

    /// <summary>What is in the emptiest of the banks that do, in joules, or 0.</summary>
    public const string CandleBank = "candle_bank";

    /// <summary>What they take from it, in watts, which <see cref="Drive.CandleSystem"/> sets, and leaves at 0 on a ship without any.</summary>
    public const string CandleDraw = "candle_draw";

    /// <summary>Every gauge, for the ship's plan.</summary>
    public static IReadOnlyList<string> Gauges { get; } =
    [
        CellsCharge, Draw, Usable, Lasts, AvionicsLive, BankCapacity, TorchFeed, TorchBanks, TorchStart, TorchLit, TorchRate, TorchDraw, TorchTap,
        CandleFeed, CandleBank, CandleDraw,
        .. BusLimit, .. BusCooling, .. BankCharge, .. BankLeads, .. BankReady, .. BankTrip, .. BusSupply, .. BusTrip,
    ];

    /// <summary>What each knob must be able to do, in order.</summary>
    internal static IEnumerable<(string Name, string[] Positions)> Knobs =>
    [
        (Battery, ["OFF", "ON"]), (Tie, ["OPEN", "SHUT"]), (Reset, ["OFF", "RESET"]),
        .. Bank.Select(n => (n, new[] { "OFF", "PRE", "ON" })), .. Bus.Concat(Avionics).Append(Torch).Append(Candles).Select(n => (n, new[] { "OFF", "ON" })),
    ];
}
