using Encke.Base.Pages;

namespace Encke.Base;

/// <summary>
/// What the game shows the player: so far, the pages of the ship's displays.
/// Apart from <see cref="BaseMod"/>, because a server has nobody to show them
/// to and never creates this class.
/// </summary>
public sealed class BaseClientMod : IClientMod
{
    /// <inheritdoc/>
    public void OnClientStart(ClientContext context)
    {
        // The order they are registered in is the order the pilot steps
        // through them; other mods' pages follow.
        Displays displays = context.Displays;
        displays.Register("flight", new FlightPage());
        displays.Register("drive", new DrivePage());
        displays.Register("standby", new StandbyPage());

        displays.ShowAtStart("MFD_L", "base:drive");
        displays.ShowAtStart("MFD_C", "base:flight");
        displays.ShowAtStart("MFD_R", "base:standby");
    }
}
