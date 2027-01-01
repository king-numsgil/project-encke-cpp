namespace Encke;

/// <summary>
/// The pages that ships' displays can show. Every page of every mod can be shown
/// on any display.
/// </summary>
/// <remarks>
/// Which displays a ship has, and what each shows as the game begins, is in its
/// <see cref="ShipPlan.Displays"/>; for the game's ships, in their JSON. What a
/// display shows is part of the ship: everyone aboard sees the same.
/// </remarks>
public sealed class Displays
{
    private readonly string _modId;
    private readonly DisplayBoard _board;
    private readonly ModContext? _mod;

    internal Displays(string modId, DisplayBoard board, ModContext? mod = null)
    {
        _modId = modId;
        _board = board;
        _mod = mod;
    }

    /// <summary>Adds a page. During <see cref="IClientMod.OnClientStart"/> only: afterwards the pages are fixed.</summary>
    /// <param name="name">
    /// Its name within this mod: lower case letters, digits and <c>_</c>,
    /// starting with a letter. To everyone else it is <c>mod:name</c>, such as
    /// <c>base:flight</c>, which can have 64 characters.
    /// </param>
    /// <param name="page">What draws it. One object can be on several displays at once.</param>
    /// <exception cref="ArgumentException">The name is badly formed or too long, or this mod has used it already.</exception>
    /// <exception cref="InvalidOperationException">The game has begun.</exception>
    public void Register(string name, IDisplayPage page)
    {
        ArgumentNullException.ThrowIfNull(name);
        ArgumentNullException.ThrowIfNull(page);
        _board.Register(_modId, name, page, panel: false);
    }

    /// <summary>
    /// Adds a page for panels, which are the displays with
    /// <see cref="ShipDisplayPlan.Knobs"/>. Only they can show it, and it has a tab
    /// only on those whose <see cref="ShipDisplayPlan.Pages"/> name it. Otherwise as
    /// <see cref="Register"/>.
    /// </summary>
    /// <param name="name">As for <see cref="Register"/>.</param>
    /// <param name="page">What draws it, from the canvas's <see cref="DisplayCanvas.Knobs"/>. One object can be on several panels at once.</param>
    /// <param name="label">What its tab says, or null for its name in capitals.</param>
    /// <exception cref="ArgumentException">The name is badly formed or too long, or this mod has used it already.</exception>
    /// <exception cref="InvalidOperationException">The game has begun.</exception>
    public void RegisterPanel(string name, IDisplayPage page, string? label = null)
    {
        ArgumentNullException.ThrowIfNull(name);
        ArgumentNullException.ThrowIfNull(page);
        _board.Register(_modId, name, page, panel: true, label);
    }

    /// <summary>
    /// Loads a picture for this mod's pages to draw with <see cref="DisplayCanvas.Image"/>, a
    /// PNG or a JPG. During <see cref="IClientMod.OnClientStart"/> only.
    /// </summary>
    /// <remarks>
    /// This returns at once, and the picture comes in with the ship's models; until then it
    /// draws nothing. It stays in video memory from then on: 1024 by 1024 texels take about 5 MB,
    /// whatever the size of the file, so make it no larger than it is seen.
    /// </remarks>
    /// <param name="file">As for <see cref="ModContext.FindFile"/>, such as <c>images/patch.png</c>.</param>
    /// <returns>The picture, to keep for the page.</returns>
    /// <exception cref="InvalidDataException">There is no such file, it is no PNG or JPG, or it has over 4096 texels one way.</exception>
    /// <exception cref="InvalidOperationException">The game has begun.</exception>
    public DisplayImage LoadImage(string file)
    {
        ArgumentNullException.ThrowIfNull(file);
        if (_board.IsSealed || _mod is null)
        {
            throw new InvalidOperationException("images are loaded during OnClientStart only");
        }
        string path = _mod.FindFile(file);
        if (DisplayImage.SizeOf(path) is not (int width and > 0, int height and > 0))
        {
            throw new InvalidDataException($"{_modId}: {file}: this is no PNG or JPG");
        }
        return Math.Max(width, height) <= DisplayImage.MostTexels
            ? new DisplayImage(Engine.AddImage(path), width, height)
            : throw new InvalidDataException($"{_modId}: {file}: {width} by {height} is too large; an image can have {DisplayImage.MostTexels} texels each way");
    }

    /// <summary>
    /// Opens a font for this mod's pages to write in, a TTF or an OTF. During
    /// <see cref="IClientMod.OnClientStart"/> only.
    /// </summary>
    /// <remarks>
    /// Each weight is a file of its own. See that its licence lets you pass it on, and put the
    /// licence beside it. The letters of every height that is used are kept in one image for all
    /// pages and fonts, so settle for a few heights.
    /// </remarks>
    /// <param name="file">As for <see cref="ModContext.FindFile"/>, such as <c>fonts/mine.ttf</c>, or the game's <c>base:fonts/Sora-Regular.ttf</c>.</param>
    /// <returns>The font, to keep for the page.</returns>
    /// <exception cref="InvalidDataException">There is no such file, or it is no font.</exception>
    /// <exception cref="InvalidOperationException">The game has begun.</exception>
    public DisplayFont LoadFont(string file)
    {
        ArgumentNullException.ThrowIfNull(file);
        if (_board.IsSealed || _mod is null)
        {
            throw new InvalidOperationException("fonts are loaded during OnClientStart only");
        }
        return Engine.AddFont(_mod.FindFile(file)) is var number and >= 0
            ? new DisplayFont(number)
            : throw new InvalidDataException($"{_modId}: {file}: this is no font that can be read; the log says more");
    }

    /// <summary>
    /// Asks for a display's next page, in the order they were registered, and
    /// after the last the first again. Like any command it arrives before the
    /// next step.
    /// </summary>
    /// <param name="ship">Which ship the display is in.</param>
    /// <param name="display">Its name there, such as <c>pilot_mfd_left</c>.</param>
    /// <param name="count">How many pages on. Nothing happens for 0 or less, or on a display without power.</param>
    /// <returns>Whether the ship has such a display.</returns>
    public bool ShowNext(ShipId ship, string display, int count = 1)
    {
        ArgumentNullException.ThrowIfNull(display);
        return _board.ShowNext(ship, display, count);
    }
}
