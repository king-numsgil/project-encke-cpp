using Encke;

namespace Grumpy;

/// <summary>Loads well and throws at the end.</summary>
public sealed class GrumpyMod : IMod
{
    public void OnLoad(ModContext context)
    {
    }

    public void OnShutdown() => throw new InvalidOperationException("not yet");
}
