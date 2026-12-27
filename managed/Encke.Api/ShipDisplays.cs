using System.Runtime.CompilerServices;
using System.Text;

namespace Encke;

/// <summary>What is lit while some knobs are all on: a dome, or a display.</summary>
internal class Powered(Knob[] power)
{
    // Until there is a power system to ask.
    public bool Lit
    {
        get
        {
            foreach (Knob knob in power)
            {
                if (!knob.IsOn)
                {
                    return false;
                }
            }
            return true;
        }
    }
}

/// <summary>A display or a panel as the simulation has it: which page it shows.</summary>
/// <param name="name">Its name.</param>
/// <param name="page">What it starts with.</param>
/// <param name="knobs">A panel's, or null for a display.</param>
/// <param name="power">What must be on for it to be lit.</param>
/// <param name="metres">How high it is.</param>
internal sealed class ShipDisplay(string name, string? page, Knob[]? knobs, Knob[] power, double metres) : Powered(power)
{
    public string Name { get; } = name;
    public double Metres { get; } = metres;
    public bool IsPanel => knobs is not null;
    public IReadOnlyList<Knob> Knobs { get; } = knobs ?? [];

    // By its full name, not its place among the pages: what is saved must
    // still mean the same with other mods installed. Null is blank.
    public string? Page { get; set; } = page;
}

/// <summary>A page's full name inside a command, which can hold no string.</summary>
[InlineArray(MostBytes)]
internal struct PageNameBytes
{
    public const int MostBytes = 64;

    private byte _first;
}

/// <summary>To show a page on a display.</summary>
internal struct ShowPage
{
    public ShipId Ship;
    public int Display;
    public int Length;
    public PageNameBytes Name;
}

/// <summary>
/// The displays of every ship and what they show. It is the simulation's, so
/// everyone aboard sees the same page on a display, and a save will have it.
/// Client halves read it, and change it by a command only.
/// </summary>
internal sealed class ShipDisplays
{
    // The engine's own id, which no mod can have.
    private const string Owner = "encke";
    private const string Command = "show_page";

    private readonly SortedDictionary<ShipId, ShipDisplay[]> _ships =
        new(Comparer<ShipId>.Create((a, b) => a.Value.CompareTo(b.Value)));

    /// <summary>Every ship's, by its id.</summary>
    public IEnumerable<(ShipId Ship, ShipDisplay Display)> All => _ships.SelectMany(s => s.Value.Select(d => (s.Key, d)));

    // Looked up, and never gone through.
    private readonly Dictionary<ShipId, Powered[]> _domes = [];

    /// <summary>A ship's, once <paramref name="knobs"/> has its knobs, among which are all that the plans name.</summary>
    public void Add(ShipId ship, IReadOnlyList<ShipDisplayPlan> displays, IReadOnlyList<ShipDomePlan> domes, ShipKnobs knobs)
    {
        Knob[] Named(IReadOnlyList<string>? names) => [.. (names ?? []).Select(n => knobs.Find(ship, n)!)];
        _ships.Add(ship, [.. displays.Select(d => new ShipDisplay(d.Name, d.Page, d.Knobs is null ? null : Named(d.Knobs), Named(d.Power), d.Height))]);
        _domes.Add(ship, [.. domes.Select(d => new Powered(Named(d.Power)))]);
    }

    /// <summary>A ship's domes that can be switched off, in the order of its plan.</summary>
    public ReadOnlySpan<Powered> DomesOf(ShipId ship) => _domes.TryGetValue(ship, out Powered[]? domes) ? domes : [];

    /// <summary>A ship's displays, in the order of its plan.</summary>
    public ReadOnlySpan<ShipDisplay> Of(ShipId ship) => _ships.TryGetValue(ship, out ShipDisplay[]? displays) ? displays : [];

    /// <summary>A display's place among its ship's, or -1.</summary>
    public int Find(ShipId ship, string name)
    {
        ReadOnlySpan<ShipDisplay> displays = Of(ship);
        for (int i = 0; i < displays.Length; ++i)
        {
            if (displays[i].Name == name)
            {
                return i;
            }
        }
        return -1;
    }

    /// <summary>Takes the command from now on. Before the queue is sealed.</summary>
    public void Listen(CommandQueue queue) => queue.Add(new CommandChannel<ShowPage>(Owner, Command, Show));

    /// <summary>What sends it.</summary>
    public static CommandSender<ShowPage> Sender(CommandQueue queue) => new(queue, queue.Find<ShowPage>(Owner, Command));

    /// <summary>The command for a page whose name fits, which <see cref="DisplayBoard.Register"/> sees to.</summary>
    public static ShowPage Ask(ShipId ship, int display, string page)
    {
        var command = new ShowPage { Ship = ship, Display = display };
        command.Length = Encoding.UTF8.GetBytes(page, command.Name);
        return command;
    }

    // Any player may, so far: which seat somebody is in is the game's to know.
    // The rest may be anything, and is ignored if it makes no sense.
    private void Show(PlayerId from, in ShowPage command)
    {
        ReadOnlySpan<ShipDisplay> displays = Of(command.Ship);
        if (command.Display < 0 || command.Display >= displays.Length || command.Length is < 1 or > PageNameBytes.MostBytes)
        {
            return;
        }
        ReadOnlySpan<byte> name = command.Name;
        displays[command.Display].Page = Encoding.UTF8.GetString(name[..command.Length]);
    }
}
