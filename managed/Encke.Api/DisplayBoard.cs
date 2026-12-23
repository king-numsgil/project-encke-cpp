using System.Text.RegularExpressions;

namespace Encke;

/// <summary>A page and the mod it came with.</summary>
internal sealed record RegisteredPage(string ModId, string Name, IDisplayPage Page)
{
    public string FullName => $"{ModId}:{Name}";
}

/// <summary>One display: what it is, and what it shows.</summary>
internal sealed class DisplayState(string name, float width, float height)
{
    public string Name { get; } = name;
    public DisplayCanvas Canvas { get; } = new(width, height);

    // Into the board's pages; -1 is blank.
    public int Start { get; set; } = -1;
    public int Current { get; set; } = -1;
}

/// <summary>Every page and every display. Mods see it through <see cref="Displays"/>.</summary>
internal sealed partial class DisplayBoard(IEnumerable<DisplayState> displays)
{
    // Pages stay in the order they were registered, which is load order, and
    // that is the same on every machine: stepping through them must be too.
    private readonly List<RegisteredPage> _pages = [];
    private bool _sealed;

    public DisplayState[] Displays { get; } = [.. displays];
    public IReadOnlyList<string> DisplayNames => [.. Displays.Select(d => d.Name)];
    public IReadOnlyList<RegisteredPage> Pages => _pages;

    [GeneratedRegex("^[a-z][a-z0-9_]*$")]
    private static partial Regex PageName();

    public void Register(string modId, string name, IDisplayPage page)
    {
        CheckOpen();
        if (!PageName().IsMatch(name))
        {
            throw new ArgumentException($"a page cannot be named \"{name}\"; use lower case letters, digits and _, starting with a letter", nameof(name));
        }
        var registered = new RegisteredPage(modId, name, page);
        if (Find(registered.FullName) >= 0)
        {
            throw new ArgumentException($"there is a page {registered.FullName} already", nameof(name));
        }
        _pages.Add(registered);
    }

    public void ShowAtStart(string display, string page)
    {
        CheckOpen();
        DisplayState state = Displays.FirstOrDefault(d => d.Name == display)
            ?? throw new ArgumentException($"there is no display {display}; there are {string.Join(", ", DisplayNames)}", nameof(display));
        int index = Find(page);
        if (index < 0)
        {
            throw new ArgumentException($"there is no page {page} yet; so far there are {string.Join(", ", _pages.Select(p => p.FullName))}", nameof(page));
        }
        state.Start = index;
        state.Current = index;
    }

    /// <summary>No more pages: every mod has started.</summary>
    public void Seal() => _sealed = true;

    /// <summary>Goes <paramref name="count"/> pages on, round to the first again. From blank, one on is the first.</summary>
    public void Step(DisplayState display, int count)
    {
        if (count > 0 && _pages.Count > 0)
        {
            display.Current = (int)(((long)display.Current + count) % _pages.Count);
        }
    }

    /// <summary>Every display back to what it started with.</summary>
    public void Reset()
    {
        foreach (DisplayState display in Displays)
        {
            display.Current = display.Start;
        }
    }

    /// <summary>What a display shows, or null while it is blank.</summary>
    public RegisteredPage? Showing(DisplayState display) => display.Current < 0 ? null : _pages[display.Current];

    private int Find(string fullName) => _pages.FindIndex(p => p.FullName == fullName);

    private void CheckOpen()
    {
        if (_sealed)
        {
            throw new InvalidOperationException("display pages are registered during OnClientStart only");
        }
    }
}
