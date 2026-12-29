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

    /// <summary>Whether a ship's file makes sense.</summary>
    /// <param name="file">Its tanks.</param>
    /// <param name="mass">The whole ship's, in kilograms, what is in them included.</param>
    /// <exception cref="InvalidDataException">It does not.</exception>
    public static void Check(TanksFile file, double mass)
    {
        foreach (TankFile tank in (TankFile[])[file.Neon, file.Pellets])
        {
            if (!(tank.Capacity > 0 && tank.Contents >= 0 && tank.Contents <= tank.Capacity && tank.Reserve >= 0 && tank.Reserve <= tank.Capacity))
            {
                throw new InvalidDataException("its tanks make no sense: one cannot hold its contents or its reserve");
            }
        }
        if (!(file.Neon.Contents + file.Pellets.Contents < mass))
        {
            throw new InvalidDataException("its tanks make no sense: what is in them weighs more than the ship");
        }
    }

    /// <summary>Sets the gauges, once all that burns has taken its part.</summary>
    /// <param name="ship">The ship they are in.</param>
    public void Tell(SimShip ship)
    {
        ship.SetGauge(TankNames.ShipMass, Mass);
        ship.SetGauge(TankNames.Neon, Neon);
        ship.SetGauge(TankNames.NeonFull, File.Neon.Capacity);
        ship.SetGauge(TankNames.NeonReserve, File.Neon.Reserve);
        ship.SetGauge(TankNames.Pellets, Pellets);
        ship.SetGauge(TankNames.PelletsFull, File.Pellets.Capacity);
    }

    /// <summary>Takes neon out, down to an empty tank.</summary>
    /// <param name="kilograms">How much, not under 0.</param>
    public void TakeNeon(double kilograms) => Neon -= Math.Min(kilograms, Neon);

    /// <summary>Takes pellets out, down to empty tanks.</summary>
    /// <param name="kilograms">How much, not under 0.</param>
    public void TakePellets(double kilograms) => Pellets -= Math.Min(kilograms, Pellets);
}
