namespace Encke;

/// <summary>Takes a command in the simulation half. See <see cref="SimCommands.Handle"/>.</summary>
/// <typeparam name="T">The command.</typeparam>
/// <param name="from">Who sent it. The game says so, not the sender, so it can be trusted.</param>
/// <param name="command">
/// What they ask. The rest of it cannot be trusted: check that this player may
/// ask it, and that its numbers make sense.
/// </param>
public delegate void CommandHandler<T>(PlayerId from, in T command) where T : unmanaged;

/// <summary>The commands that a mod's simulation half takes, in <see cref="SimContext.Commands"/>.</summary>
public sealed class SimCommands
{
    private readonly string _modId;
    private readonly CommandQueue _queue;

    internal SimCommands(string modId, CommandQueue queue)
    {
        _modId = modId;
        _queue = queue;
    }

    /// <summary>
    /// Takes a command from now on. To be called during
    /// <see cref="ISimMod.OnSimStart"/> only. The handler runs just before a
    /// step, for every command sent since the last, in the order they were
    /// sent.
    /// </summary>
    /// <typeparam name="T">
    /// The command: a struct of numbers, bools and other such structs, with no
    /// string or other object in it, since it will have to cross a network.
    /// </typeparam>
    /// <param name="name">Its name within this mod, by which the client half sends it.</param>
    /// <param name="handler">What to do with one.</param>
    /// <exception cref="ArgumentException">This mod takes a command of that name already.</exception>
    /// <exception cref="InvalidOperationException">The game has begun.</exception>
    public void Handle<T>(string name, CommandHandler<T> handler) where T : unmanaged
    {
        ArgumentException.ThrowIfNullOrEmpty(name);
        ArgumentNullException.ThrowIfNull(handler);
        _queue.Add(new CommandChannel<T>(_modId, name, handler));
    }
}

/// <summary>The commands that a mod's client half can send, in <see cref="ClientContext.Commands"/>.</summary>
public sealed class ClientCommands
{
    private readonly string _modId;
    private readonly CommandQueue _queue;

    internal ClientCommands(string modId, CommandQueue queue)
    {
        _modId = modId;
        _queue = queue;
    }

    /// <summary>What sends one of this mod's commands. Get it once, as the client half starts, and keep it.</summary>
    /// <typeparam name="T">The same type that the simulation half handles.</typeparam>
    /// <param name="name">The name that the simulation half handles it by.</param>
    /// <exception cref="ArgumentException">This mod's simulation half takes no such command, or takes it as another type.</exception>
    public CommandSender<T> Sender<T>(string name) where T : unmanaged
    {
        ArgumentException.ThrowIfNullOrEmpty(name);
        return new CommandSender<T>(_queue, _queue.Find<T>(_modId, name));
    }
}

/// <summary>Sends a command to the simulation half, as this computer's player.</summary>
/// <typeparam name="T">The command.</typeparam>
public sealed class CommandSender<T> where T : unmanaged
{
    private readonly CommandQueue _queue;
    private readonly CommandChannel<T> _channel;

    internal CommandSender(CommandQueue queue, CommandChannel<T> channel)
    {
        _queue = queue;
        _channel = channel;
    }

    /// <summary>
    /// Sends it. It is a request: it arrives before the next step at the
    /// soonest, and the simulation half may refuse it.
    /// </summary>
    /// <param name="command">What to ask.</param>
    public void Send(in T command) => _queue.Send(_channel, in command);
}

/// <summary>One kind of command, and those of it that wait.</summary>
internal abstract class CommandChannel(string modId, string name)
{
    public string ModId { get; } = modId;
    public string Name { get; } = name;
    public string FullName => $"{ModId}:{Name}";

    public abstract void Deliver(int index);
    public abstract void Clear();
}

internal sealed class CommandChannel<T>(string modId, string name, CommandHandler<T> handler) : CommandChannel(modId, name)
    where T : unmanaged
{
    private readonly List<(PlayerId From, T Command)> _waiting = [];

    public int Add(PlayerId from, in T command)
    {
        _waiting.Add((from, command));
        return _waiting.Count - 1;
    }

    public override void Deliver(int index)
    {
        (PlayerId from, T command) = _waiting[index];
        handler(from, in command);
    }

    public override void Clear() => _waiting.Clear();
}

/// <summary>
/// Every command on its way from the client halves to the simulation halves,
/// in the order sent across all of them. In one process so far; this is where a
/// network goes.
/// </summary>
internal sealed class CommandQueue
{
    private readonly List<CommandChannel> _channels = [];
    private readonly List<(CommandChannel Channel, int Index)> _order = [];
    private bool _sealed;

    /// <summary>Whose commands are sent here: this computer's player.</summary>
    public PlayerId LocalPlayer { get; set; }

    /// <summary>What is being delivered, for a report if its handler throws.</summary>
    public CommandChannel? Delivering { get; private set; }

    /// <summary>How often what waited has been delivered.</summary>
    public ulong Deliveries { get; private set; }

    public void Add(CommandChannel channel)
    {
        if (_sealed)
        {
            throw new InvalidOperationException("commands are taken on during OnSimStart only");
        }
        if (_channels.Any(c => c.FullName == channel.FullName))
        {
            throw new ArgumentException($"{channel.FullName} is handled already");
        }
        _channels.Add(channel);
    }

    /// <summary>No more channels: every simulation half has started.</summary>
    public void Seal() => _sealed = true;

    public CommandChannel<T> Find<T>(string modId, string name) where T : unmanaged
    {
        CommandChannel channel = _channels.FirstOrDefault(c => c.ModId == modId && c.Name == name)
            ?? throw new ArgumentException($"the simulation half of {modId} takes no command \"{name}\"");
        return channel as CommandChannel<T>
            ?? throw new ArgumentException($"{channel.FullName} is not handled as a {typeof(T).Name}");
    }

    public void Send<T>(CommandChannel<T> channel, in T command) where T : unmanaged =>
        _order.Add((channel, channel.Add(LocalPlayer, in command)));

    public void Deliver()
    {
        for (int i = 0; i < _order.Count; ++i)
        {
            Delivering = _order[i].Channel;
            Delivering.Deliver(_order[i].Index);
        }
        Delivering = null;
        ++Deliveries;
        _order.Clear();
        foreach (CommandChannel channel in _channels)
        {
            channel.Clear();
        }
    }
}
