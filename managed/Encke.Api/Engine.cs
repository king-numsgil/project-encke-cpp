using System.Runtime.CompilerServices;
using System.Text;
using Encke.Wire;

// Calls through the wire's function pointers pass values as they lie in
// memory: bool is one byte, and nothing is converted or copied. ModHost, which
// has the entry points, says the same.
[assembly: DisableRuntimeMarshalling]

namespace Encke;

/// <summary>The calls into the engine, for the rest of this assembly to wrap.</summary>
internal static unsafe class Engine
{
    private static EngineApi s_api;

    /// <summary>Keeps a copy of the engine's table. ModHost does this before any mod is loaded.</summary>
    public static void Connect(EngineApi* api) => s_api = *api;

    // What SimWorld adds. Without an engine, as in tests, there is no world.

    public static void AddStar(StarSpawn* star)
    {
        if (s_api.AddStar != null)
        {
            s_api.AddStar(star);
        }
    }

    public static void AddBody(BodySpawn* body)
    {
        if (s_api.AddBody != null)
        {
            s_api.AddBody(body);
        }
    }

    public static void AddShip(ShipSpawn* ship)
    {
        if (s_api.AddShip != null)
        {
            s_api.AddShip(ship);
        }
    }

    public static bool OnGround(GroundPose* pose) => s_api.OnGround != null && s_api.OnGround(pose);

    /// <summary>Has a picture loaded, and says which number it goes by.</summary>
    public static int AddImage(string file)
    {
        if (s_api.AddImage == null)
        {
            return 0;
        }
        byte[] text = Encoding.UTF8.GetBytes(file);
        fixed (byte* start = text)
        {
            return s_api.AddImage(start, text.Length);
        }
    }

    /// <summary>Opens a font, and says which number it goes by, or -1 if it does not open.</summary>
    public static int AddFont(string file)
    {
        if (s_api.AddFont == null)
        {
            return 0;
        }
        byte[] text = Encoding.UTF8.GetBytes(file);
        fixed (byte* start = text)
        {
            return s_api.AddFont(start, text.Length);
        }
    }

    /// <summary>How far a character moves the pen, over the height of its line. Without an engine, half of it.</summary>
    public static float FontStep(int font, uint character) => s_api.FontStep != null ? s_api.FontStep(font, character) : 0.5f;

    /// <summary>
    /// Logs why the game is about to stop, whole, and hands it to the engine
    /// for the crash report.
    /// </summary>
    public static void Fault(string report)
    {
        Log(LogLevel.Error, "", report);
        if (s_api.Fault != null)
        {
            byte[] text = Encoding.UTF8.GetBytes(report);
            fixed (byte* start = text)
            {
                s_api.Fault(start, text.Length);
            }
        }
    }

    /// <summary>
    /// Writes <paramref name="message"/> a line at a time, each after
    /// <paramref name="prefix"/>: the engine's log cuts long lines, and a stack
    /// trace in one of them would lose its end.
    /// </summary>
    public static void Log(LogLevel level, string prefix, string message)
    {
        foreach (ReadOnlySpan<char> line in message.AsSpan().EnumerateLines())
        {
            byte[] text = Encoding.UTF8.GetBytes(string.Concat(prefix, line));
            fixed (byte* start = text)
            {
                if (s_api.Log != null)
                {
                    s_api.Log(level, start, text.Length);
                }
                else
                {
                    // Not connected: in this assembly's own tests.
                    Console.Error.WriteLine($"{level}: {prefix}{line}");
                }
            }
        }
    }
}
