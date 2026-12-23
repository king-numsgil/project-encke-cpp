using Encke;
using Hello;

namespace Polite;

// Uses another mod's code. mod.json lists "hello" under "dependencies", so
// Hello has always loaded before this does.
public sealed class PoliteMod : IMod
{
    public void OnLoad(ModContext context)
    {
        context.Log.Info($"{Greeting.For("pilot")} How are you?");
    }
}
