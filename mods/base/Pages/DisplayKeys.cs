namespace Encke.Base.Pages;

/// <summary>
/// The keys that step the pilot's displays on through the pages. They work the
/// seat the player is in, and so far there is only the pilot's to be in.
/// </summary>
internal sealed class DisplayKeys
{
    private readonly Displays _displays;

    // Each key, and the display it steps. The ships' files give these names to
    // the three at the pilot's seat; on a ship without them the keys do nothing.
    private readonly (InputAction Key, string Display)[] _keys;

    public DisplayKeys(ClientContext context)
    {
        _displays = context.Displays;
        _keys =
        [
            (context.Input.Action("next_page_left"), "pilot_mfd_left"),
            (context.Input.Action("next_page_centre"), "pilot_mfd_centre"),
            (context.Input.Action("next_page_right"), "pilot_mfd_right"),
        ];
    }

    /// <summary>Asks for as many pages on as each key was pressed.</summary>
    public void Update(in PlayerInput input)
    {
        if (!input.InSeat)
        {
            return;
        }
        foreach ((InputAction key, string display) in _keys)
        {
            _displays.ShowNext(input.Ship, display, key.Fired);
        }
    }
}
