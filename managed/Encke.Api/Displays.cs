namespace Encke;

/// <summary>
/// The pages that the ship's multifunction displays can show. Every page of
/// every mod can be shown on any display: the pilot steps each through them, in
/// the order they were registered.
/// </summary>
/// <remarks>
/// To be used during <see cref="IClientMod.OnClientStart"/> only. Afterwards the
/// pages are fixed, and both methods throw
/// <see cref="InvalidOperationException"/>.
/// </remarks>
public sealed class Displays
{
    private readonly string _modId;
    private readonly DisplayBoard _board;

    internal Displays(string modId, DisplayBoard board)
    {
        _modId = modId;
        _board = board;
    }

    /// <summary>
    /// The names of the displays there are, from the left: at the pilot's seat
    /// <c>seat_left</c>, <c>seat_centre</c> and <c>seat_right</c>.
    /// </summary>
    public IReadOnlyList<string> Names => _board.DisplayNames;

    /// <summary>Adds a page.</summary>
    /// <param name="name">
    /// Its name within this mod: lower case letters, digits and <c>_</c>,
    /// starting with a letter. To everyone else it is <c>mod:name</c>, such as
    /// <c>base:flight</c>.
    /// </param>
    /// <param name="page">What draws it. One object can be on several displays at once.</param>
    /// <exception cref="ArgumentException">The name is badly formed, or this mod has used it already.</exception>
    public void Register(string name, IDisplayPage page)
    {
        ArgumentNullException.ThrowIfNull(name);
        ArgumentNullException.ThrowIfNull(page);
        _board.Register(_modId, name, page);
    }

    /// <summary>
    /// Chooses what a display shows when the game starts. If several mods
    /// choose for one display, the last to load has its way. One that nobody
    /// chooses for is blank until the pilot steps it.
    /// </summary>
    /// <param name="display">One of <see cref="Names"/>.</param>
    /// <param name="page">
    /// A page's full name, such as <c>base:flight</c>. It must be registered
    /// already, so it is this mod's or that of one it depends on.
    /// </param>
    /// <exception cref="ArgumentException">There is no such display, or no such page yet.</exception>
    public void ShowAtStart(string display, string page)
    {
        ArgumentNullException.ThrowIfNull(display);
        ArgumentNullException.ThrowIfNull(page);
        _board.ShowAtStart(display, page);
    }
}
