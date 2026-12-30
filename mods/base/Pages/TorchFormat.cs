using Encke.Base.Drive;

namespace Encke.Base.Pages;

/// <summary>How the pages write what the <see cref="TorchSystem"/> says.</summary>
internal static class TorchFormat
{
    /// <summary>What keeps it from burning, in a word or two: eleven characters at most, for the smallest displays.</summary>
    public static string NameOf(TorchHold hold) => hold switch
    {
        TorchHold.Bell => "BELL GONE",
        TorchHold.Overheat => "OVERHEAT",
        TorchHold.Power => "NO POWER",
        TorchHold.Field => "NO FIELD",
        TorchHold.Feed => "NO FEED",
        TorchHold.Pellets => "NO PELLETS",
        TorchHold.Drivers => "LASERS COLD",
        TorchHold.Ignite => "NOT ARMED",
        TorchHold.Tap => "NO TAP",
        TorchHold.Lever => "LEVER TO 0",
        TorchHold.Coolant => "NO COOLANT",
        TorchHold.Banks => "MORE BANKS",
        TorchHold.Charge => "BANKS LOW",
        TorchHold.Candles => "ON CANDLES",
        _ => "READY",
    };

    /// <summary>What it is doing.</summary>
    public static TorchStage StageOf(in ShipInstruments ship) => (TorchStage)PowerFormat.Read(in ship, TorchNames.Stage);

    /// <summary>What keeps it from burning.</summary>
    public static TorchHold HoldOf(in ShipInstruments ship) => (TorchHold)PowerFormat.Read(in ship, TorchNames.Hold);
}
