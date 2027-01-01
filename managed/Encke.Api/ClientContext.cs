namespace Encke;

/// <summary>What a mod's client half can reach, handed to it in <see cref="IClientMod.OnClientStart"/>.</summary>
public sealed class ClientContext
{
    internal ClientContext(ModContext mod, DisplayBoard board, InputActions actions, CommandQueue queue)
    {
        Mod = mod;
        Displays = new Displays(mod.Id, board, mod);
        Input = new Input(actions);
        Commands = new ClientCommands(mod.Id, queue);
    }

    /// <summary>The mod itself: its id, version, folder and log. The same object its other halves are given.</summary>
    public ModContext Mod { get; }

    /// <summary>The pages of the ship's displays, and the pictures on them.</summary>
    public Displays Displays { get; }

    /// <summary>What the player does with their controls.</summary>
    public Input Input { get; }

    /// <summary>How to ask something of the simulation, the only way to change anything in it.</summary>
    public ClientCommands Commands { get; }
}
