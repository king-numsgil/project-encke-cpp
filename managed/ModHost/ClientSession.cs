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
    private readonly ShipId _ship;
    private readonly ShipSignals _signals;
    private readonly List<(ModContext Mod, IClientMod Instance)> _halves = [];

    // For its planets, which do not change while a game runs.
    private readonly SimWorld _world;

    private ClientSession(LoadedMods mods, SimWorld world, ShipSignals signals, ShipId ship, DisplayBoard board, InputActions actions, CommandQueue commands)
    {
        _mods = mods;
        _world = world;
        _signals = signals;
        _ship = ship;
        _board = board;
        _actions = actions;
        _commands = commands;
    }

    /// <summary>Creates every mod's <see cref="IClientMod"/>, in load order.</summary>
    /// <param name="mods">The mods.</param>
    /// <param name="sim">The game's simulation halves.</param>
    /// <param name="ship">The ship whose displays are drawn.</param>
    /// <param name="displays">Those of them that the engine draws, in its order.</param>
    /// <param name="count">How many.</param>
    /// <param name="actions">The player's actions.</param>
    /// <returns>The session, or null if one threw, which the engine has been told.</returns>
    public static ClientSession? Start(LoadedMods mods, SimSession sim, ShipId ship, DisplayInfo* displays, int count, InputActions actions)
    {
        CommandQueue commands = sim.Commands;
        var states = new List<DisplayState>();
        for (int i = 0; i < count; ++i)
        {
            string name = Encoding.UTF8.GetString(displays[i].Name, displays[i].NameLength);
            int place = sim.Bus.Client.Displays.Find(ship, name);
            states.Add(new DisplayState(name, displays[i].Width, displays[i].Height, place < 0 ? null : sim.Bus.Client.Displays.Of(ship)[place], displays[i].Scale));
        }

        var board = new DisplayBoard(states, ship, sim.Bus.Client.Displays, commands);
        var session = new ClientSession(mods, sim.World, sim.Bus.Client, ship, board, actions, commands);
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
        if (board.DropLostPages(sim.Bus.Sim.Displays) is { Count: > 0 } lost)
        {
            Engine.Log(LogLevel.Warn, "saves: ", $"no mod has the pages {string.Join(", ", lost)} any more");
            sim.Bus.Publish();
        }
        try
        {
            board.CheckPages();
        }
        catch (InvalidDataException e)
        {
            // Files can be patched, so whose mistake it is cannot be told.
            Engine.Fault(new FaultReport("looking for the pages that ships' displays start with",
                "the one that has the ship, or one that patches its file; the log has every patch", e)
                .Displays(board, null).Mods(mods.Found).ToString());
            return null;
        }
        return session;
    }

    /// <summary>Asks for a page on one of the displays.</summary>
    /// <returns>Whether there are such a display and page.</returns>
    public bool Show(string display, string page) => _board.Show(_ship, display, page);

    /// <summary>Asks for one of the ship's knobs to be turned.</summary>
    /// <returns>Whether there are such a knob and position.</returns>
    public bool Turn(string knob, string position)
    {
        if (_signals.Knobs.Find(_ship, knob) is not { } found || found.Find(position) is not (var index and >= 0))
        {
            return false;
        }
        _board.Turn(_ship, found, index);
        return true;
    }

    /// <summary>Hands every mod this frame's input.</summary>
    /// <returns>Whether none threw, as for <see cref="Frame"/>.</returns>
    public bool Input(ClientInput* input)
    {
        _actions.Take(input->Actions, input->ActionCount);
        var player = new PlayerInput(new PlayerId(input->Player), new ShipId(input->Ship), input->InSeat);
        _commands.LocalPlayer = player.Player;
        _board.Point(input->Pointed, input->PointedX, input->PointedY, input->Presses > 0, input->Scroll);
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
        var ship = new ShipInstruments(new ShipReadings(in *frame->Live, _world), new ShipReadings(in *frame->Held, _world))
        {
            Knobs = _signals.Knobs,
            Gauges = _signals.Gauges,
            Ship = _ship,
        };
        ReadOnlySpan<Powered> domes = _signals.Displays.DomesOf(_ship);
        for (int i = 0; i < frame->DomeCount; ++i)
        {
            frame->DomesLit[i] = i >= domes.Length || domes[i].Lit ? (byte)1 : (byte)0;
        }
        ReadOnlySpan<Gauge[]> glows = _signals.GlowsOf(_ship);
        for (int i = 0; i < 4 * frame->GlowCount; ++i)
        {
            Gauge[] heat = i / 4 < glows.Length ? glows[i / 4] : [];
            frame->Glows[i] = heat.Length == 0 ? 0 : (float)Math.Max(0, heat[heat.Length == 1 ? 0 : i % 4].Value);
        }
        ReadOnlySpan<(ShipMovePlan Plan, Gauge Gauge)> moves = _signals.MovesOf(_ship);
        for (int i = 0; i < frame->MoveCount; ++i)
        {
            frame->Moves[i] = i < moves.Length ? (float)moves[i].Plan.At(moves[i].Gauge.Value) : 0;
        }
        ReadOnlySpan<ShipSignals.PlumeGauges> plumes = _signals.PlumesOf(_ship);
        for (int i = 0; i < frame->PlumeCount; ++i)
        {
            ShipSignals.PlumeGauges? plume = i < plumes.Length ? plumes[i] : null;
            frame->Plumes[3 * i] = (float)Math.Max(0, plume?.Strength.Value ?? 0);
            frame->Plumes[3 * i + 1] = (float)Math.Clamp(plume?.Neon?.Value ?? 0, 0, 1);
            frame->Plumes[3 * i + 2] = (float)Math.Max(0, plume?.Pulses?.Value ?? 0);
        }
        int count = Math.Min(frame->DisplayCount, _board.Displays.Length);
        for (int i = 0; i < count; ++i)
        {
            DisplayState display = _board.Displays[i];
            display.Canvas.Begin();
            frame->Displays[i].Lit = display.Lit;
            if (!display.Lit)
            {
                display.Canvas.Finish(&frame->Displays[i]);
                continue;
            }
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
            _board.Finish(display);
            display.Canvas.Finish(&frame->Displays[i]);
        }
        return true;
    }
}
