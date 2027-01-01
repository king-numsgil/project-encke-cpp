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
    private DisplayKeys _displayKeys = null!;

    /// <inheritdoc/>
    public void OnClientStart(ClientContext context)
    {
        _pilot = new PilotInput(context);
        _displayKeys = new DisplayKeys(context);

        // The order they are registered in is the order the pilot steps
        // through them; other mods' pages follow. Which display starts with
        // which page is in the ship's file, in ships/.
        Displays displays = context.Displays;
        displays.Register("flight", new FlightPage());
        displays.Register("orbit", new OrbitPage());
        displays.Register("power", new PowerPage());
        displays.Register("standby", new StandbyPage());

        // For panels, so no display steps to them. Which panel has a tab for which
        // is in the ship's file too.
        displays.RegisterPanel("switches", new SwitchesPage());
        displays.RegisterPanel("power_panel", new PowerPanelPage(), label: "POWER");
        displays.RegisterPanel("cooling_panel", new CoolingPanelPage(), label: "COOLING");
        displays.RegisterPanel("hull_panel", new HullPanelPage(), label: "HULL");
        displays.RegisterPanel("torch_panel", new TorchPanelPage(), label: "TORCH");
        displays.RegisterPanel("candle_panel", new CandlePanelPage(), label: "CANDLES");

        // The wall of the commons counts as a panel, one without knobs, so that it has
        // no tabs and its page is not among the cockpit's.
        displays.RegisterPanel("commons", new CommonsPage(displays.LoadFont("fonts/Sora-SemiBold.ttf"), displays.LoadImage("images/glow.png")));
    }

    /// <inheritdoc/>
    public void OnInput(in PlayerInput input)
    {
        _pilot.Update(in input);
        _displayKeys.Update(in input);
    }
}
