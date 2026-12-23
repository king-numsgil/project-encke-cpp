namespace Encke;

/// <summary>
/// A player, for as long as the game runs. There is one so far, but nothing may
/// count on that: always act on the player a command came from.
/// </summary>
/// <param name="Value">The number, from 1. 0 is nobody.</param>
public readonly record struct PlayerId(uint Value)
{
    /// <summary>Nobody: an empty seat.</summary>
    public static PlayerId None => default;

    /// <inheritdoc/>
    public override string ToString() => Value == 0 ? "nobody" : $"player {Value}";
}

/// <summary>A ship, for as long as the game runs.</summary>
/// <param name="Value">The number, from 1. 0 is no ship.</param>
public readonly record struct ShipId(uint Value)
{
    /// <summary>No ship.</summary>
    public static ShipId None => default;

    /// <inheritdoc/>
    public override string ToString() => Value == 0 ? "no ship" : $"ship {Value}";
}
