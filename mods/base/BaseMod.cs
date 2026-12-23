namespace Encke.Base;

/// <summary>
/// The game itself, which is a mod like any other: it has no access that
/// another mod lacks. This class is there from the start to the end; the rules
/// are in <see cref="BaseSimMod"/>, and what the player sees and does in
/// <see cref="BaseClientMod"/>. docs/roadmap.md has what comes next.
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
