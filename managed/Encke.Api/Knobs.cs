namespace Encke;

/// <summary>
/// Something on a ship that can be set by hand: a switch, a selector. The
/// simulation has it, so everyone aboard sees it stand the same way.
/// </summary>
/// <remarks>
/// A ship's knobs are in its <see cref="ShipPlan.Knobs"/>. There is one way to
/// turn one, whoever does: a command that arrives before the next step.
/// </remarks>
public sealed class Knob
{
    private readonly string[] _positions;

    internal Knob(KnobPlan plan, int place)
    {
        Name = plan.Name;
        Label = plan.Label;
        Place = place;
        _positions = [.. plan.Positions];
        Index = Array.IndexOf(_positions, plan.Start);
    }

    /// <summary>Its own among the ship's, such as <c>battery</c>.</summary>
    public string Name { get; }

    /// <summary>What a panel writes beside it, for people.</summary>
    public string Label { get; }

    /// <summary>The names of what it can be set to, in order.</summary>
    public IReadOnlyList<string> Positions => _positions;

    /// <summary>Which of <see cref="Positions"/> it is in, from 0.</summary>
    public int Index { get; internal set; }

    /// <summary>The position it is in.</summary>
    public string Position => _positions[Index];

    /// <summary>Whether it is in any position but the first, which is off.</summary>
    public bool IsOn => Index > 0;

    // Among its ship's.
    internal int Place { get; }

    internal int Find(string position) => Array.IndexOf(_positions, position);
}

/// <summary>To turn a knob.</summary>
internal readonly record struct TurnKnob(ShipId Ship, int Knob, int Position);

/// <summary>The knobs of every ship. The simulation's; client halves read them, and turn them by a command only.</summary>
internal sealed class ShipKnobs
{
    private const string Owner = "encke";
    private const string Command = "turn_knob";

    // Looked up, and never gone through.
    private readonly Dictionary<ShipId, Knob[]> _ships = [];

    public void Add(ShipId ship, IReadOnlyList<KnobPlan> knobs) => _ships.Add(ship, [.. knobs.Select((k, i) => new Knob(k, i))]);

    /// <summary>A ship's knob by its name, or null.</summary>
    public Knob? Find(ShipId ship, string name)
    {
        if (_ships.TryGetValue(ship, out Knob[]? knobs))
        {
            // No lambda, which would be garbage: pages ask every frame.
            foreach (Knob knob in knobs)
            {
                if (knob.Name == name)
                {
                    return knob;
                }
            }
        }
        return null;
    }

    /// <summary>Takes the command from now on. Before the queue is sealed.</summary>
    public void Listen(CommandQueue queue) => queue.Add(new CommandChannel<TurnKnob>(Owner, Command, Turn));

    /// <summary>What sends it.</summary>
    public static CommandSender<TurnKnob> Sender(CommandQueue queue) => new(queue, queue.Find<TurnKnob>(Owner, Command));

    // Any player may, so far: which seat somebody is in is the game's to know.
    private void Turn(PlayerId from, in TurnKnob command)
    {
        if (_ships.TryGetValue(command.Ship, out Knob[]? knobs) && command.Knob >= 0 && command.Knob < knobs.Length
            && command.Position >= 0 && command.Position < knobs[command.Knob].Positions.Count)
        {
            knobs[command.Knob].Index = command.Position;
        }
    }
}
