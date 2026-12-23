namespace Encke;

/// <summary>
/// The client half of a mod: what the player at this computer sees. A mod's
/// DLL has at most one public class implementing this, with a constructor that
/// takes nothing, and the game creates one of it. It must be another class than
/// the mod's <see cref="IMod"/>, and a mod may have either without the other.
/// </summary>
/// <remarks>
/// <para>
/// The two are apart because a server has no screen: it will never create this
/// class. Nothing the game's rules depend on belongs here.
/// </para>
/// <para>
/// Every method is called on the game's main thread. One that throws stops the
/// game, with a crash report.
/// </para>
/// </remarks>
public interface IClientMod
{
    /// <summary>
    /// Called once, when the game can draw, after every mod's
    /// <see cref="IMod.OnLoad"/>. Every mod this one depends on has already
    /// been through its own. Register display pages here.
    /// </summary>
    /// <param name="context">What the client half can reach. It stays valid until the game ends.</param>
    void OnClientStart(ClientContext context);
}
