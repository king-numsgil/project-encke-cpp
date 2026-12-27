using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;
using Encke.Wire;

[assembly: DisableRuntimeMarshalling]

namespace Encke.ModHost;

/// <summary>
/// What the engine calls. An exception that reached it would end the process
/// without a word, so every method here catches everything.
/// </summary>
internal static unsafe class Bridge
{
    private static LoadedMods? s_mods;
    private static SimSession? s_sim;
    private static ClientSession? s_client;

    // Outlives a game, as the bindings do.
    private static readonly InputActions s_actions = new();

    /// <summary>
    /// The one method the engine looks up by name (src/mods/mod_host.cpp).
    /// Swaps tables with it and loads the mods.
    /// </summary>
    /// <returns>0, or -1 if the mods did not load, which is logged, or -2 if the two sides were not built together.</returns>
    [UnmanagedCallersOnly]
    private static int Bootstrap(BootstrapArguments* arguments)
    {
        try
        {
            // Nothing past the version means anything if it differs, the log
            // included, so this goes to the console.
            List<string> errors = arguments->Version == WireLayout.Version
                ? WireLayout.Check()
                : [$"the engine was built with wire {arguments->Version:x16} and ModHost with {WireLayout.Version:x16}; rebuild both"];
            if (errors.Count > 0)
            {
                Console.Error.WriteLine($"ModHost: {string.Join("; ", errors)}");
                return -2;
            }

            Engine.Connect(arguments->Engine);
            arguments->Managed->ClientStart = &ClientStart;
            arguments->Managed->ClientShowPage = &ClientShowPage;
            arguments->Managed->ClientTurnKnob = &ClientTurnKnob;
            arguments->Managed->ClientFrame = &ClientFrame;
            arguments->Managed->ClientActions = &ClientActions;
            arguments->Managed->ClientInput = &ClientInput;
            arguments->Managed->SimStart = &SimStart;
            arguments->Managed->SimStep = &SimStep;
            arguments->Managed->Shutdown = &Shutdown;
            arguments->Managed->Exit = &Exit;

            Engine.Log(LogLevel.Info, "", $".NET {Environment.Version}, Encke.Api {typeof(IMod).Assembly.GetName().Version!.ToString(3)}");
            s_mods = LoadedMods.Load(Encoding.UTF8.GetString(arguments->ModsPath, arguments->ModsPathLength));
            return s_mods is null ? -1 : 0;
        }
        catch (Exception e)
        {
            Report("Bootstrap", e);
            return -1;
        }
    }

    [UnmanagedCallersOnly]
    private static int ClientStart(uint ship, DisplayInfo* displays, int count)
    {
        try
        {
            s_client = s_mods is null || s_sim is null ? null : ClientSession.Start(s_mods, s_sim, new ShipId(ship), displays, count, s_actions);
            return s_client is null ? -1 : 0;
        }
        catch (Exception e)
        {
            Report("ClientStart", e);
            return -1;
        }
    }

    [UnmanagedCallersOnly]
    private static bool ClientShowPage(byte* display, int displayLength, byte* page, int pageLength)
    {
        try
        {
            return s_client is not null
                && s_client.Show(Encoding.UTF8.GetString(display, displayLength), Encoding.UTF8.GetString(page, pageLength));
        }
        catch (Exception e)
        {
            Report("ClientShowPage", e);
            return false;
        }
    }

    [UnmanagedCallersOnly]
    private static bool ClientTurnKnob(byte* knob, int knobLength, byte* position, int positionLength)
    {
        try
        {
            return s_client is not null
                && s_client.Turn(Encoding.UTF8.GetString(knob, knobLength), Encoding.UTF8.GetString(position, positionLength));
        }
        catch (Exception e)
        {
            Report("ClientTurnKnob", e);
            return false;
        }
    }

    [UnmanagedCallersOnly]
    private static int ClientFrame(ClientFrame* frame)
    {
        try
        {
            return s_client is not null && s_client.Frame(frame) ? 0 : -1;
        }
        catch (Exception e)
        {
            Report("ClientFrame", e);
            return -1;
        }
    }

    [UnmanagedCallersOnly]
    private static void ClientActions(ActionName* names, int count)
    {
        try
        {
            var actions = new string[count];
            for (int i = 0; i < count; ++i)
            {
                actions[i] = Encoding.UTF8.GetString(names[i].Name, names[i].NameLength);
            }
            s_actions.SetNames(actions);
        }
        catch (Exception e)
        {
            Report("ClientActions", e);
        }
    }

    [UnmanagedCallersOnly]
    private static int ClientInput(ClientInput* input)
    {
        try
        {
            return s_client is not null && s_client.Input(input) ? 0 : -1;
        }
        catch (Exception e)
        {
            Report("ClientInput", e);
            return -1;
        }
    }

    [UnmanagedCallersOnly]
    private static int SimStart(byte* scene, int length)
    {
        try
        {
            // The client halves hold the old game's command senders.
            s_client = null;
            s_sim = s_mods is null ? null : SimSession.Start(s_mods, Encoding.UTF8.GetString(scene, length));
            return s_sim is null ? -1 : 0;
        }
        catch (Exception e)
        {
            Report("SimStart", e);
            return -1;
        }
    }

    [UnmanagedCallersOnly]
    private static int SimStep(Wire.SimStep* step)
    {
        try
        {
            return s_sim is not null && s_sim.Step(step) ? 0 : -1;
        }
        catch (Exception e)
        {
            Report("SimStep", e);
            return -1;
        }
    }

    [UnmanagedCallersOnly]
    private static int Shutdown()
    {
        try
        {
            s_client = null;
            s_sim = null;
            bool clean = s_mods?.Shutdown() ?? true;
            s_mods = null;
            return clean ? 0 : -1;
        }
        catch (Exception e)
        {
            Report("Shutdown", e);
            return -1;
        }
    }

    [UnmanagedCallersOnly]
    private static void Exit(int code)
    {
        try
        {
            Environment.Exit(code);
        }
        catch (Exception e)
        {
            Report("Exit", e);
        }
    }

    private static void Report(string where, Exception e)
    {
        try
        {
            // A mistake of ModHost's own: a mod's is caught where it is known
            // whose it is.
            var report = new FaultReport($"in ModHost.{where}", null, e);
            Engine.Fault((s_mods is null ? report : report.Mods(s_mods.Found)).ToString());
        }
        catch
        {
            // Nowhere left to say it.
        }
    }
}
