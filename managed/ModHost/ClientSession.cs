using System.Text;
using Encke.Wire;

namespace Encke.ModHost;

/// <summary>The mods' client halves, for one game: their input, the displays and the pages on them.</summary>
internal sealed unsafe class ClientSession
{
    private readonly LoadedMods _mods;
    private readonly DisplayBoard _board;
    private readonly InputActions _actions;
    private readonly CommandQueue _commands;
    private readonly List<(ModContext Mod, IClientMod Instance)> _halves = [];

    private ClientSession(LoadedMods mods, DisplayBoard board, InputActions actions, CommandQueue commands)
    {
        _mods = mods;
        _board = board;
        _actions = actions;
        _commands = commands;
    }

    /// <summary>Creates every mod's <see cref="IClientMod"/>, in load order.</summary>
    /// <returns>The session, or null if one threw, which the engine has been told.</returns>
    public static ClientSession? Start(LoadedMods mods, DisplayInfo* displays, int count, InputActions actions, CommandQueue commands)
    {
        var states = new List<DisplayState>();
        for (int i = 0; i < count; ++i)
        {
            states.Add(new DisplayState(Encoding.UTF8.GetString(displays[i].Name, displays[i].NameLength), displays[i].Width, displays[i].Height));
        }

        var board = new DisplayBoard(states);
        var session = new ClientSession(mods, board, actions, commands);
        foreach (ModHalf half in mods.ClientHalves)
        {
            try
            {
                var instance = (IClientMod)Activator.CreateInstance(half.Type)!;
                instance.OnClientStart(new ClientContext(half.Mod, board, actions, commands));
                session._halves.Add((half.Mod, instance));
            }
            catch (Exception e)
            {
                Engine.Fault(new FaultReport($"starting its client half, {half.Type.FullName}", mods.Describe(half.Mod.Id), e)
                    .Displays(board, null).Mods(mods.Found).ToString());
                return null;
            }
        }
        board.Seal();
        Engine.Log(LogLevel.Info, "mods: ", board.Pages.Count == 0 ? "no display pages" : $"display pages {string.Join(", ", board.Pages.Select(p => p.FullName))}");
        return session;
    }

    /// <summary>Hands every mod this frame's input.</summary>
    /// <returns>Whether none threw, as for <see cref="Frame"/>.</returns>
    public bool Input(ClientInput* input)
    {
        _actions.Take(input->Actions, input->ActionCount);
        var player = new PlayerInput(new PlayerId(input->Player), new ShipId(input->Ship), input->InSeat);
        _commands.LocalPlayer = player.Player;
        foreach ((ModContext mod, IClientMod instance) in _halves)
        {
            try
            {
                instance.OnInput(in player);
            }
            catch (Exception e)
            {
                Engine.Fault(new FaultReport("reading the player's input", _mods.Describe(mod.Id), e)
                    .Section("player").Line(player.ToString()).Mods(_mods.Found).ToString());
                return false;
            }
        }
        return true;
    }

    /// <summary>Draws every display's page.</summary>
    /// <returns>Whether none threw. If one did, the engine has been told all there is to tell, and the game is to stop.</returns>
    public bool Frame(ClientFrame* frame)
    {
        var ship = new ShipInstruments(new ShipReadings(in *frame->Live), new ShipReadings(in *frame->Held));
        int count = Math.Min(frame->DisplayCount, _board.Displays.Length);
        for (int i = 0; i < count; ++i)
        {
            DisplayState display = _board.Displays[i];
            _board.Step(display, frame->Displays[i].NextPage);
            display.Canvas.Begin();
            if (_board.Showing(display) is { } page)
            {
                try
                {
                    page.Page.Draw(display.Canvas, in ship);
                }
                catch (Exception e)
                {
                    Engine.Fault(new FaultReport($"drawing the page {page.FullName} on {display.Name}", _mods.Describe(page.ModId), e)
                        .Ship(in ship).Displays(_board, display).Mods(_mods.Found).ToString());
                    return false;
                }
            }
            display.Canvas.Finish(&frame->Displays[i]);
        }
        return true;
    }
}
