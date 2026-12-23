namespace Encke.Base;

/// <summary>
/// The game itself, which is a mod like any other: it has no access that
/// another mod lacks. This half is the rules, which so far are none; docs/roadmap.md
/// has what moves in here, and when. What the player sees is
/// <see cref="BaseClientMod"/>.
/// </summary>
public sealed class BaseMod : IMod
{
    private ModContext? _context;

    /// <inheritdoc/>
    public void OnLoad(ModContext context)
    {
        // Kept, because this is the only time the game hands it over.
        _context = context;
        context.Log.Info($"{context.Name} {context.Version} is ready");
    }

    /// <inheritdoc/>
    public void OnShutdown()
    {
        _context?.Log.Info("goodbye");
    }
}
