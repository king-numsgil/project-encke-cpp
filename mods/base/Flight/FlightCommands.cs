namespace Encke.Base.Flight;

// What the client half asks of the simulation half. Each is a request: the
// simulation half knows who sent it and decides (Helm.cs).

/// <summary>To sit down at a ship's controls. Refused if somebody else does.</summary>
/// <param name="Ship">Which ship.</param>
public readonly record struct TakeSeat(ShipId Ship);

/// <summary>To get up from them. The controls centre themselves.</summary>
/// <param name="Ship">Which ship.</param>
public readonly record struct LeaveSeat(ShipId Ship);

/// <summary>
/// How the pilot holds the controls, sent every frame. Only the last before a
/// step counts, and one from anybody but the pilot counts for nothing.
/// </summary>
/// <param name="Ship">Which ship.</param>
/// <param name="Controls">How they are held, until the next such command. Flight assist is a switch, which <see cref="ToggleAssist"/> works, and stays as it is.</param>
public readonly record struct FlyShip(ShipId Ship, FlightControls Controls);

/// <summary>To switch flight assist on or off. Nothing from anybody but the pilot.</summary>
/// <param name="Ship">Which ship.</param>
public readonly record struct ToggleAssist(ShipId Ship);
