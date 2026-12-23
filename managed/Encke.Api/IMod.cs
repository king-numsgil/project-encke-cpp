namespace Encke;

/// <summary>
/// The part of a mod that is there from the game's start to its end, whatever is
/// played. The rules are in its <see cref="ISimMod"/>, and what the player sees
/// and does in its <see cref="IClientMod"/>. A mod's DLL has at most one public
/// class implementing this, with a constructor that takes nothing, and the game
/// creates one of it. A DLL with none of the three is a library: other mods can
/// use its types, and nothing in it is called.
/// </summary>
/// <remarks>
/// Every method is called on the game's main thread. One that throws stops the
/// game from starting, or at shutdown is logged and passed over.
/// </remarks>
public interface IMod
{
    /// <summary>
    /// Called once, as the game starts and before its window opens. Every mod
    /// this one depends on has already been through its own.
    /// </summary>
    /// <param name="context">What the game knows of this mod. It stays valid until the process ends, so keep it.</param>
    void OnLoad(ModContext context);

    /// <summary>
    /// Called once, as the game ends, while the engine is still up. Every mod
    /// that depends on this one has already been through its own.
    /// </summary>
    void OnShutdown()
    {
    }
}
