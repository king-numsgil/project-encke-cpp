namespace Encke;

/// <summary>
/// The simulation half of a mod: the rules, which are the same for every
/// player. A mod's DLL has at most one public class implementing this, with a
/// constructor that takes nothing. It must be another class than the mod's
/// <see cref="IMod"/> and <see cref="IClientMod"/>.
/// </summary>
/// <remarks>
/// <para>
/// With several players only the host runs this half, so it cannot see a
/// screen, a key or a camera. What a player wants reaches it as a command, sent
/// by the client half (<see cref="ClientContext.Commands"/>).
/// </para>
/// <para>
/// A new object is made for each game, so keep the game's state in its fields
/// and none in static ones. Every method is called on the game's main thread.
/// One that throws stops the game, with a crash report.
/// </para>
/// </remarks>
public interface ISimMod
{
    /// <summary>
    /// Called once as a game begins, before its first step and before any
    /// client half starts. Every mod this one depends on has already been
    /// through its own. Say here which commands to take, and put in the world
    /// what the game begins with, or, if it goes on from a save
    /// (<see cref="SimContext.Saved"/>), what that says.
    /// </summary>
    /// <param name="context">What the simulation half can reach. It stays valid until the game ends.</param>
    void OnSimStart(SimContext context);

    /// <summary>
    /// Called for every step of the simulation, for every mod before any mod's
    /// <see cref="OnStep"/>, to say how each ship's controls stand. Dependencies go
    /// first: the game puts there what the pilot asks, in
    /// <see cref="SimShip.Controls"/>, and a mod that depends on it can read that and
    /// change it, as an autopilot does. The last word is what the ship is flown by.
    /// </summary>
    /// <remarks>As for <see cref="OnStep"/>: decide from the step and your own state alone, and allocate nothing.</remarks>
    /// <param name="step">The step, and the ships in it. Valid during the call only.</param>
    void OnControls(in SimStep step)
    {
    }

    /// <summary>
    /// Called for every step of the simulation, sixty in each second of game
    /// time however fast the screen is drawn, after the commands that came
    /// since the last one and every mod's <see cref="OnControls"/>. Dependencies go
    /// first.
    /// </summary>
    /// <remarks>
    /// Decide from the step and your own state alone. A clock, a random number
    /// without a fixed seed, or the order of a <c>HashSet</c> would make two
    /// runs of one flight differ. Allocate nothing, as when drawing.
    /// </remarks>
    /// <param name="step">The step, and the ships in it. Valid during the call only.</param>
    void OnStep(in SimStep step)
    {
    }

    /// <summary>
    /// Called when the game is saved, between two steps: write down what is in your fields
    /// that a game must have to go on. The next <see cref="OnSimStart"/> that has a
    /// <see cref="SimContext.Saved"/> reads it.
    /// </summary>
    /// <remarks>The game goes on after it, so change nothing. One that throws stops the game, and nothing is saved.</remarks>
    /// <param name="save">Where to. Valid during the call only.</param>
    void OnSave(SaveWriter save)
    {
    }
}

/// <summary>What a mod's simulation half can reach, handed to it in <see cref="ISimMod.OnSimStart"/>.</summary>
public sealed class SimContext
{
    internal SimContext(ModContext mod, CommandQueue queue, SimWorld world, SaveDocument? saved = null)
    {
        Mod = mod;
        Commands = new SimCommands(mod.Id, queue);
        World = world;
        Saved = saved is null ? null : new SavedGame(mod.Id, mod.Log, saved);
    }

    /// <summary>The mod itself: its id, version, folder and log. The same object its other halves are given.</summary>
    public ModContext Mod { get; }

    /// <summary>What players ask for.</summary>
    public SimCommands Commands { get; }

    /// <summary>What there is: ships, planets, stars. Every mod adds to the same one.</summary>
    public SimWorld World { get; }

    /// <summary>
    /// The save this game goes on from, or null for a new one. With one, put back the ships
    /// that were yours in place of adding those a new game begins with.
    /// </summary>
    public SavedGame? Saved { get; }
}
