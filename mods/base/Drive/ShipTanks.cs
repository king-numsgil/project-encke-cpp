namespace Encke.Base.Drive;

/// <summary>What is in a ship's tanks, and so what she weighs. The torch and the candles burn from the same ones.</summary>
/// <param name="file">What they hold as the game begins.</param>
/// <param name="mass">The whole ship's as the game begins, in kilograms, what is in the tanks included.</param>
public sealed class ShipTanks(TanksFile file, double mass)
{
    private readonly double _dryMass = mass - file.Neon.Contents - file.Pellets.Contents;

    /// <summary>What they are like.</summary>
    public TanksFile File { get; } = file;

    /// <summary>The neon aboard, in kilograms.</summary>
    public double Neon { get; private set; } = file.Neon.Contents;

    /// <summary>The pellets aboard, in kilograms.</summary>
    public double Pellets { get; private set; } = file.Pellets.Contents;

    /// <summary>What the ship weighs now, in kilograms.</summary>
    public double Mass => _dryMass + Neon + Pellets;

    /// <summary>The neon that the torch may still take, in kilograms: all but what the candles land on.</summary>
    public double NeonOverReserve => Math.Max(0, Neon - File.Neon.Reserve);

    /// <summary>Takes neon out, down to an empty tank.</summary>
    /// <param name="kilograms">How much, not under 0.</param>
    public void TakeNeon(double kilograms) => Neon -= Math.Min(kilograms, Neon);

    /// <summary>Takes pellets out, down to empty tanks.</summary>
    /// <param name="kilograms">How much, not under 0.</param>
    public void TakePellets(double kilograms) => Pellets -= Math.Min(kilograms, Pellets);
}
