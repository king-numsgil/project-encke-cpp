using Encke;

namespace Hello;

// The game looks for one public class that implements IMod, and creates it.
public sealed class HelloMod : IMod
{
    private ModContext? _context;

    // Called once, as the game starts.
    public void OnLoad(ModContext context)
    {
        _context = context;
        context.Log.Info(Greeting.For("world"));
    }

    // Called once, as it ends. A mod with nothing to do here can leave it out.
    public void OnShutdown()
    {
        _context?.Log.Info("Goodbye!");
    }
}

// Public, so another mod that depends on this one can call it.
public static class Greeting
{
    public static string For(string who) => $"Hello, {who}!";
}
