using Encke;

namespace Fine;

/// <summary>Loads before b_null does, so must be shut down when that one fails.</summary>
public sealed class FineMod : IMod
{
    private ModContext? _context;

    public void OnLoad(ModContext context) => _context = context;

    public void OnShutdown() => _context!.Log.Info("shut down");
}
