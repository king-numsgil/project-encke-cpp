using Encke.Base.Drive;

namespace Encke.Base.Pages;

/// <summary>How the pages write what the <see cref="CandleSystem"/> says.</summary>
internal static class CandleFormat
{
    /// <summary>What each candle is called.</summary>
    public static readonly string[] Letters = ["A", "B", "C", "D"];

    // For one that is lit alone: the candle across from it, which it needs. In a field,
    // so that no frame makes strings.
    private static readonly string[] s_needs = ["NEEDS C", "NEEDS D", "NEEDS A", "NEEDS B"];

    /// <summary>What a candle is doing, what it can do next, or what keeps it from starting: eleven characters at most, for the smallest displays.</summary>
    /// <param name="ship">The ship.</param>
    /// <param name="candle">Which, from 0.</param>
    public static string NameOf(in ShipInstruments ship, int candle) => StageOf(in ship, candle) switch
    {
        CandleStage.Heating => "HEATING",
        CandleStage.Lit => IsPaired(in ship, candle) ? "LIT" : s_needs[candle],
        CandleStage.Hot when HoldOf(in ship, candle) == CandleHold.None => "CAN LIGHT",
        _ => HoldOf(in ship, candle) switch
        {
            CandleHold.Overheat => "OVERHEAT",
            CandleHold.Power => "NO POWER",
            CandleHold.Doors => "DOORS",
            CandleHold.Neon => "NO NEON",
            CandleHold.Empty => "TANK EMPTY",
            CandleHold.Field => "NO MAGNETS",
            CandleHold.Banks => "BANKS LOW",
            _ => "CAN HEAT",
        },
    };

    /// <summary>Green while the lever works it, or nothing is in its way, and red once it has tripped.</summary>
    /// <param name="ship">The ship.</param>
    /// <param name="candle">Which, from 0.</param>
    public static Colour ColourOf(in ShipInstruments ship, int candle) => StageOf(in ship, candle) switch
    {
        CandleStage.Lit => IsPaired(in ship, candle) ? Style.Good : Style.Warning,
        CandleStage.Out => HoldOf(in ship, candle) switch
        {
            CandleHold.None => Style.Good,
            CandleHold.Overheat => Style.Danger,
            _ => Style.Warning,
        },
        _ => Style.Warning,
    };

    /// <summary>What it is doing.</summary>
    public static CandleStage StageOf(in ShipInstruments ship, int candle) => (CandleStage)PowerFormat.Read(in ship, CandleNames.Stage[candle]);

    /// <summary>Whether the lever may work it.</summary>
    public static bool IsPaired(in ShipInstruments ship, int candle) => PowerFormat.Read(in ship, CandleNames.Paired[candle]) > 0;

    /// <summary>Whether the lever works the candles, and not the torch.</summary>
    public static bool HaveLever(in ShipInstruments ship) => ship.Knob(CandleNames.Lever) is { IsOn: true };

    /// <summary>Why the lever moves none of them, as of the one that has come furthest, or null while it moves some.</summary>
    public static string? WhyNone(in ShipInstruments ship)
    {
        int furthest = 0;
        for (int i = 0; i < CandleNames.Count; ++i)
        {
            if (IsPaired(in ship, i))
            {
                return null;
            }
            furthest = StageOf(in ship, i) > StageOf(in ship, furthest) ? i : furthest;
        }
        return NameOf(in ship, furthest);
    }

    private static CandleHold HoldOf(in ShipInstruments ship, int candle) => (CandleHold)PowerFormat.Read(in ship, CandleNames.Hold[candle]);
}
