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
    private static ClientSession? s_client;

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
            arguments->Managed->ClientFrame = &ClientFrame;
            arguments->Managed->ClientReset = &ClientReset;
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
    private static int ClientStart(DisplayInfo* displays, int count)
    {
        try
        {
            s_client = s_mods is null ? null : ClientSession.Start(s_mods, displays, count);
            return s_client is null ? -1 : 0;
        }
        catch (Exception e)
        {
            Report("ClientStart", e);
            return -1;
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
    private static void ClientReset()
    {
        try
        {
            s_client?.Reset();
        }
        catch (Exception e)
        {
            Report("ClientReset", e);
        }
    }

    [UnmanagedCallersOnly]
    private static int Shutdown()
    {
        try
        {
            s_client = null;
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
