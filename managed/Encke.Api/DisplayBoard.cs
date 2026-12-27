using System.Text;
using System.Text.RegularExpressions;

namespace Encke;

/// <summary>A page and the mod it came with.</summary>
internal sealed class RegisteredPage(string modId, string name, IDisplayPage page)
{
    public string ModId { get; } = modId;
    public IDisplayPage Page { get; } = page;
    public string FullName { get; } = $"{modId}:{name}";
}

/// <summary>A display that is drawn at this computer.</summary>
/// <param name="name">Its name.</param>
/// <param name="width">Of its canvas.</param>
/// <param name="height">Of its canvas.</param>
/// <param name="state">The simulation's end of it, or null if the ship has no such display, which stays blank.</param>
internal sealed class DisplayState(string name, float width, float height, ShipDisplay? state)
{
    public string Name { get; } = name;
    public DisplayCanvas Canvas { get; } = new(width, height);
    public string? Page => state?.Page;
}

/// <summary>
/// Every page, and the displays that this computer draws. Mods see it through
/// <see cref="Displays"/>. What a display shows is the simulation's, in
/// <see cref="ShipDisplays"/>.
/// </summary>
internal sealed partial class DisplayBoard(IEnumerable<DisplayState> displays, ShipDisplays ships, CommandQueue commands)
{
    // Pages stay in the order they were registered, which is load order, and
    // that is the same on every machine: stepping through them must be too.
    private readonly List<RegisteredPage> _pages = [];
    private readonly CommandQueue _commands = commands;
    private readonly CommandSender<ShowPage> _show = ShipDisplays.Sender(commands);
    private bool _sealed;

    // What was asked for and is not there yet: a second press before the next
    // step goes on from the first, not from what the display still shows.
    private readonly List<(ShipId Ship, int Display, int Page)> _asked = [];
    private ulong _askedAt;

    public DisplayState[] Displays { get; } = [.. displays];
    public IReadOnlyList<RegisteredPage> Pages => _pages;

    [GeneratedRegex("^[a-z][a-z0-9_]*$")]
    private static partial Regex PageName();

    public void Register(string modId, string name, IDisplayPage page)
    {
        if (_sealed)
        {
            throw new InvalidOperationException("display pages are registered during OnClientStart only");
        }
        if (!PageName().IsMatch(name))
        {
            throw new ArgumentException($"a page cannot be named \"{name}\"; use lower case letters, digits and _, starting with a letter", nameof(name));
        }
        var registered = new RegisteredPage(modId, name, page);
        if (Encoding.UTF8.GetByteCount(registered.FullName) > PageNameBytes.MostBytes)
        {
            throw new ArgumentException($"{registered.FullName} is too long; with the mod's id a page's name can have {PageNameBytes.MostBytes} characters", nameof(name));
        }
        if (Find(registered.FullName) >= 0)
        {
            throw new ArgumentException($"there is a page {registered.FullName} already", nameof(name));
        }
        _pages.Add(registered);
    }

    /// <summary>No more pages: every mod has started.</summary>
    public void Seal() => _sealed = true;

    /// <summary>Once every page is there, whether each that a ship's display starts with is.</summary>
    /// <exception cref="InvalidDataException">Some are not. It names them all.</exception>
    public void CheckPages()
    {
        var missing = new List<string>();
        foreach ((ShipId ship, ShipDisplay display) in ships.All)
        {
            if (display.Page is not null && Find(display.Page) < 0)
            {
                missing.Add($"the display {display.Name} of {ship} starts with \"{display.Page}\"");
            }
        }
        if (missing.Count > 0)
        {
            throw new InvalidDataException($"{string.Join("; ", missing)}: no mod has such a page; there are {string.Join(", ", _pages.Select(p => p.FullName))}");
        }
    }

    /// <summary>Asks for a page. False if there is no such display or page.</summary>
    public bool Show(ShipId ship, string display, string page)
    {
        int at = ships.Find(ship, display);
        int index = Find(page);
        if (at < 0 || index < 0)
        {
            return false;
        }
        Ask(ship, at, index);
        return true;
    }

    /// <summary>
    /// Asks for the page <paramref name="count"/> further on, round to the first
    /// again. From blank, one on is the first. False if there is no such display.
    /// </summary>
    public bool ShowNext(ShipId ship, string display, int count)
    {
        int at = ships.Find(ship, display);
        if (at < 0)
        {
            return false;
        }
        if (count > 0 && _pages.Count > 0)
        {
            Ask(ship, at, (int)(((long)Latest(ship, at) + count) % _pages.Count));
        }
        return true;
    }

    /// <summary>What a display shows, or null while it is blank.</summary>
    public RegisteredPage? Showing(DisplayState display) => Find(display.Page) is var index and >= 0 ? _pages[index] : null;

    private void Ask(ShipId ship, int display, int page)
    {
        ForgetWhatArrived();
        _asked.Add((ship, display, page));
        _show.Send(ShipDisplays.Ask(ship, display, _pages[page].FullName));
    }

    // The page a display shows, or is about to; -1 for none.
    private int Latest(ShipId ship, int display)
    {
        ForgetWhatArrived();
        for (int i = _asked.Count - 1; i >= 0; --i)
        {
            if (_asked[i].Ship == ship && _asked[i].Display == display)
            {
                return _asked[i].Page;
            }
        }
        return Find(ships.Of(ship)[display].Page);
    }

    private void ForgetWhatArrived()
    {
        if (_askedAt != _commands.Deliveries)
        {
            _asked.Clear();
            _askedAt = _commands.Deliveries;
        }
    }

    // A loop, since a lambda would be garbage every frame.
    private int Find(string? fullName)
    {
        for (int i = 0; i < _pages.Count; ++i)
        {
            if (_pages[i].FullName == fullName)
            {
                return i;
            }
        }
        return -1;
    }
}
