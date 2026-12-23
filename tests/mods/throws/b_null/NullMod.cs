using System.Runtime.CompilerServices;
using Encke;

namespace Null;

/// <summary>
/// Reads through null: a real access violation, which .NET must turn into an
/// exception before AddressSanitizer takes it for a crash.
/// </summary>
public sealed class NullMod : IMod
{
    private int _value = 1;

    public void OnLoad(ModContext context) => context.Log.Info($"{Read(null)}");

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int Read(NullMod? mod) => mod!._value++;
}
