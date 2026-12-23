namespace Encke;

/// <summary>
/// The client half of a mod: what the player at this computer sees and does. A
/// mod's DLL has at most one public class implementing this, with a constructor
/// that takes nothing. It must be another class than the mod's
/// <see cref="IMod"/> and <see cref="ISimMod"/>, and a mod may have any of the
/// three without the others.
/// </summary>
/// <remarks>
/// <para>
/// The halves are apart because a server has no screen: it will never create
/// this class. Nothing the game's rules depend on belongs here.
/// </para>
/// <para>
/// A new object is made for each game. Every method is called on the game's
/// main thread. One that throws stops the game, with a crash report.
/// </para>
/// </remarks>
public interface IClientMod
{
    /// <summary>
    /// Called once as a game begins, when it can draw, after every mod's
    /// <see cref="ISimMod.OnSimStart"/>. Every mod this one depends on has
    /// already been through its own. Register display pages here, and get the
    /// actions and command senders you need.
    /// </summary>
    /// <param name="context">What the client half can reach. It stays valid until the game ends.</param>
    void OnClientStart(ClientContext context);

    /// <summary>
    /// Called every frame, before the steps of the simulation that the frame
    /// takes, which may be none or several. Read the actions here and send
    /// commands. Allocate nothing, as when drawing.
    /// </summary>
    /// <param name="input">The player, and the ship they are in.</param>
    void OnInput(in PlayerInput input)
    {
    }
}
