using System.Text;
using System.Text.RegularExpressions;

namespace Encke;

/// <summary>A page and the mod it came with.</summary>
internal sealed class RegisteredPage(string modId, string name, IDisplayPage page, bool panel, string? label)
{
    public string ModId { get; } = modId;
    public IDisplayPage Page { get; } = page;
    public string FullName { get; } = $"{modId}:{name}";

    /// <summary>On its tab.</summary>
    public string Label { get; } = label ?? name.Replace('_', ' ').ToUpperInvariant();

    /// <summary>For panels, and not for displays.</summary>
    public bool IsPanel { get; } = panel;
}

/// <summary>A display or a panel that is drawn at this computer.</summary>
/// <param name="name">Its name.</param>
/// <param name="width">Of its canvas.</param>
/// <param name="height">Of the whole of it, tabs included.</param>
/// <param name="state">The simulation's end of it, or null if the ship has no such display, which stays blank.</param>
/// <param name="scale">How many texels it has to a unit.</param>
internal sealed class DisplayState(string name, float width, float height, ShipDisplay? state, float scale = 1)
{
    public string Name { get; } = name;
    public bool IsPanel { get; } = state is null or { IsPanel: true };

    /// <summary>A display always, and a panel that has several pages.</summary>
    public bool HasTabs { get; } = state is { HasTabs: true };
    public DisplayCanvas Canvas { get; } = new(width, state is { HasTabs: true } ? height - DisplayTabs.Height : height, state, scale);
    public string? Page => state?.Page;

    /// <summary>The pages a panel has tabs for, by their full names.</summary>
    public IReadOnlyList<string> Pages => state?.Pages ?? [];

    /// <summary>The same by their places among the board's, once they have been looked up.</summary>
    public List<int>? Tabs { get; set; }

    /// <summary>How high the whole of it is on the ship.</summary>
    public double Metres { get; } = state?.Metres ?? 0.2;
    public bool Lit => state?.Lit ?? true;
}

/// <summary>
/// Every page, and the displays that this computer draws. Mods see it through
/// <see cref="Displays"/>. What a display shows is the simulation's, in
/// <see cref="ShipDisplays"/>.
/// </summary>
internal sealed partial class DisplayBoard(IEnumerable<DisplayState> displays, ShipId drawn, ShipDisplays ships, CommandQueue commands)
{
    // Pages stay in the order they were registered, which is load order, and
    // that is the same on every machine: stepping through them must be too.
    // _tabs has the places of those that displays can show.
    private readonly List<RegisteredPage> _pages = [];
    private readonly List<int> _tabs = [];
    private readonly CommandQueue _commands = commands;
    private readonly CommandSender<ShowPage> _show = ShipDisplays.Sender(commands);
    private readonly CommandSender<TurnKnob> _turn = ShipKnobs.Sender(commands);
    private readonly CommandSender<ScrollList> _scroll = ShipDisplays.Scroller(commands);
    private bool _sealed;

    // What was asked for and is not there yet: a second press before the next
    // step goes on from the first, not from what the display still shows.
    private readonly List<(ShipId Ship, int Display, int Page)> _asked = [];
    private readonly List<(int Display, string List, float To)> _scrolled = [];
    private ulong _askedAt;

    public DisplayState[] Displays { get; } = [.. displays];
    public IReadOnlyList<RegisteredPage> Pages => _pages;

    [GeneratedRegex("^[a-z][a-z0-9_]*$")]
    private static partial Regex PageName();

    public void Register(string modId, string name, IDisplayPage page, bool panel, string? label = null)
    {
        if (_sealed)
        {
            throw new InvalidOperationException("display pages are registered during OnClientStart only");
        }
        if (!PageName().IsMatch(name))
        {
            throw new ArgumentException($"a page cannot be named \"{name}\"; use lower case letters, digits and _, starting with a letter", nameof(name));
        }
        var registered = new RegisteredPage(modId, name, page, panel, label);
        if (Encoding.UTF8.GetByteCount(registered.FullName) > PageNameBytes.MostBytes)
        {
            throw new ArgumentException($"{registered.FullName} is too long; with the mod's id a page's name can have {PageNameBytes.MostBytes} characters", nameof(name));
        }
        if (Find(registered.FullName) >= 0)
        {
            throw new ArgumentException($"there is a page {registered.FullName} already", nameof(name));
        }
        if (!panel)
        {
            _tabs.Add(_pages.Count);
        }
        _pages.Add(registered);
    }

    /// <summary>No more pages: every mod has started.</summary>
    public void Seal() => _sealed = true;

    public bool IsSealed => _sealed;

    /// <summary>
    /// Puts displays that a save has on a page that is gone, or that no longer suits them, back
    /// to the one they start with. Before <see cref="CheckPages"/>, which would stop the game.
    /// </summary>
    /// <param name="simulation">The simulation's end of them.</param>
    /// <returns>What to say of each.</returns>
    public List<string> DropLostPages(ShipDisplays simulation)
    {
        var lost = new List<string>();
        foreach ((ShipId ship, ShipDisplay display) in simulation.All)
        {
            int page = Find(display.Page);
            if (display.Page is not null && display.Page != display.Start && (page < 0 || _pages[page].IsPanel != display.IsPanel))
            {
                lost.Add($"{display.Page} on {display.Name} of {ship}");
                display.Show(display.Start);
            }
        }
        return lost;
    }

    /// <summary>Once every page is there, whether each that a ship's display starts with or has a tab for is, and suits it.</summary>
    /// <exception cref="InvalidDataException">Some are not. It names them all.</exception>
    public void CheckPages()
    {
        var missing = new List<string>();
        foreach ((ShipId ship, ShipDisplay display) in ships.All)
        {
            Check("starts with", display.Page);
            foreach (string tab in display.Pages)
            {
                // The first page is one of them, and has been told of.
                Check("has a tab for", tab == display.Page ? null : tab);
            }

            void Check(string does, string? name)
            {
                int page = Find(name);
                if (name is not null && page < 0)
                {
                    missing.Add($"the display {display.Name} of {ship} {does} \"{name}\", and no mod has such a page");
                }
                else if (page >= 0 && _pages[page].IsPanel != display.IsPanel)
                {
                    missing.Add($"the display {display.Name} of {ship} {does} \"{name}\", which is a page for {(display.IsPanel ? "displays, and this is a panel" : "panels, and this is none")}");
                }
            }
        }
        if (missing.Count > 0)
        {
            throw new InvalidDataException($"{string.Join("; ", missing)}; there are {string.Join(", ", _pages.Select(p => p.FullName))}");
        }
    }

    /// <summary>Asks for a page. False if there is no such display or page, or the page does not suit it.</summary>
    public bool Show(ShipId ship, string display, string page)
    {
        int at = ships.Find(ship, display);
        int index = Find(page);
        if (at < 0 || index < 0 || _pages[index].IsPanel != ships.Of(ship)[at].IsPanel)
        {
            return false;
        }
        // A panel with tabs shows those pages alone.
        IReadOnlyList<string> pages = ships.Of(ship)[at].Pages;
        if (pages.Count > 0 && !pages.Contains(page))
        {
            return false;
        }
        Ask(ship, at, index);
        return true;
    }

    /// <summary>
    /// Asks for the page <paramref name="count"/> further on, round to the first
    /// again. From blank, one on is the first. Nothing on a panel, or a display
    /// without power. False if there is no such display.
    /// </summary>
    public bool ShowNext(ShipId ship, string display, int count)
    {
        int at = ships.Find(ship, display);
        if (at < 0)
        {
            return false;
        }
        ShipDisplay state = ships.Of(ship)[at];
        if (count > 0 && _tabs.Count > 0 && !state.IsPanel && state.Lit)
        {
            Ask(ship, at, _tabs[(int)(((long)_tabs.IndexOf(Latest(ship, at)) + count) % _tabs.Count)]);
        }
        return true;
    }

    /// <summary>What a display shows, or null while it is blank.</summary>
    public RegisteredPage? Showing(DisplayState display) => Find(display.Page) is var index and >= 0 ? _pages[index] : null;

    /// <summary>What goes over a page: the tabs, and where the player points.</summary>
    public void Finish(DisplayState display)
    {
        // Whatever clip the page forgot is not theirs.
        display.Canvas.SetClip(Edges.Whole);
        if (display.HasTabs)
        {
            List<int> tabs = display.IsPanel ? display.Tabs ??= Places(display.Pages) : _tabs;
            DisplayTabs.Draw(display.Canvas, _pages, tabs, tabs.IndexOf(Find(display.Page)));
        }
        DisplayTabs.DrawPointer(display.Canvas, display.Metres, edged: display.IsPanel);
    }

    private List<int> Places(IReadOnlyList<string> pages) => [.. pages.Select(Find).Where(p => p >= 0)];

    /// <summary>Points at a display, or at none for -1, and scrolls and presses what is there, as it was last drawn.</summary>
    /// <param name="display">Its place among <see cref="Displays"/>.</param>
    /// <param name="x">Where on it.</param>
    /// <param name="y">Where on it.</param>
    /// <param name="press">Whether to press there.</param>
    /// <param name="notches">How far to scroll there, in notches of a wheel, up for more than 0.</param>
    public void Point(int display, float x, float y, bool press, float notches = 0)
    {
        foreach (DisplayState other in Displays)
        {
            other.Canvas.Pointer = null;
        }
        if (display < 0 || display >= Displays.Length || !Displays[display].Lit)
        {
            return;
        }
        DisplayState state = Displays[display];
        state.Canvas.Pointer = (x, y);
        if (notches != 0 && state.Canvas.ScrollAt(x, y) is { } list)
        {
            Scroll(state, in list, -notches * DisplayLayout.Notch);
        }
        if (!press || state.Canvas.At(x, y) is not { } area)
        {
            return;
        }
        if (area.Knob is { } knob)
        {
            _turn.Send(new TurnKnob(drawn, knob.Place, area.Index));
        }
        else if (area.Scroll >= 0)
        {
            ScrollArea bar = state.Canvas.ScrollAt(area.Scroll);
            Scroll(state, in bar, area.Index * bar.Step);
        }
        else if (ships.Find(drawn, state.Name) is var at and >= 0)
        {
            Ask(drawn, at, area.Index);
        }
    }

    /// <summary>Asks for a knob to be turned.</summary>
    public void Turn(ShipId ship, Knob knob, int position) => _turn.Send(new TurnKnob(ship, knob.Place, position));

    // From where it is, or is about to be.
    private void Scroll(DisplayState state, in ScrollArea list, float by)
    {
        int at = ships.Find(drawn, state.Name);
        if (at < 0 || state.Page is not { } page)
        {
            return;
        }
        ForgetWhatArrived();
        float from = ships.Of(drawn)[at].ScrollOf(page, list.List);
        foreach ((int display, string name, float asked) in _scrolled)
        {
            from = display == at && name == list.List ? asked : from;
        }
        from = Math.Clamp(from, 0, list.Most);
        float to = Math.Clamp(from + by, 0, list.Most);
        if (to != from)
        {
            _scrolled.Add((at, list.List, to));
            _scroll.Send(ShipDisplays.Ask(drawn, at, page, list.List, to));
        }
    }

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
            _scrolled.Clear();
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
