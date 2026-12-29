namespace Encke.Base.Drive;

/// <summary>The gauges that a ship's <see cref="ShipTanks"/> set, all in kilograms.</summary>
public static class TankNames
{
    /// <summary>What the ship weighs now.</summary>
    public const string ShipMass = "ship_mass";

    /// <summary>The neon aboard.</summary>
    public const string Neon = "tank_neon";

    /// <summary>What its tank holds.</summary>
    public const string NeonFull = "tank_neon_full";

    /// <summary>What the torch leaves of it.</summary>
    public const string NeonReserve = "tank_neon_reserve";

    /// <summary>The pellets aboard.</summary>
    public const string Pellets = "tank_pellets";

    /// <summary>What their tanks hold.</summary>
    public const string PelletsFull = "tank_pellets_full";

    /// <summary>Every gauge, for the ship's plan.</summary>
    public static IReadOnlyList<string> Gauges { get; } = [ShipMass, Neon, NeonFull, NeonReserve, Pellets, PelletsFull];
}
