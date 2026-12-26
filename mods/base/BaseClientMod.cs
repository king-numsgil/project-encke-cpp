using Encke.Base.Flight;
using Encke.Base.Pages;

namespace Encke.Base;

/// <summary>
/// What the player at this computer sees and does: the pages of the ship's
/// displays, and flying from the seat. Apart from <see cref="BaseSimMod"/>,
/// because a server has nobody at it and never creates this class.
/// </summary>
public sealed class BaseClientMod : IClientMod
{
    private PilotInput _pilot = null!;

    /// <inheritdoc/>
    public void OnClientStart(ClientContext context)
    {
        _pilot = new PilotInput(context);

        // The order they are registered in is the order the pilot steps
        // through them; other mods' pages follow.
        Displays displays = context.Displays;
        displays.Register("flight", new FlightPage());
        displays.Register("drive", new DrivePage());
        displays.Register("standby", new StandbyPage());

        displays.ShowAtStart("seat_left", "base:drive");
        displays.ShowAtStart("seat_centre", "base:flight");
        displays.ShowAtStart("seat_right", "base:standby");
    }

    /// <inheritdoc/>
    public void OnInput(in PlayerInput input) => _pilot.Update(in input);
}
