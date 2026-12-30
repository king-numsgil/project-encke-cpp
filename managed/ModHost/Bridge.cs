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

    // Where the universes are, and the one that the next game goes on from.
    private static SaveFiles? s_saves;
    private static SaveDocument? s_pending;

    // What the engine was last given a list of, pinned while it may read it.
    private static byte[] s_saveText = [];
    private static SaveInfo[] s_saveInfos = [];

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
            arguments->Managed->SavesAt = &SavesAt;
            arguments->Managed->SaveList = &SaveList;
            arguments->Managed->SaveNew = &SaveNew;
            arguments->Managed->SaveWrite = &SaveWrite;
            arguments->Managed->SaveRead = &SaveRead;
            arguments->Managed->SaveDelete = &SaveDelete;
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
            SaveDocument? saved = s_pending;
            s_pending = null;
            s_sim = s_mods is null ? null : SimSession.Start(s_mods, saved?.Scene ?? Encoding.UTF8.GetString(scene, length), saved);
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
    private static void SavesAt(byte* directory, int length)
    {
        try
        {
            s_saves = new SaveFiles(Encoding.UTF8.GetString(directory, length));
            s_pending = null;
        }
        catch (Exception e)
        {
            Report("SavesAt", e);
        }
    }

    [UnmanagedCallersOnly]
    private static bool SaveList(SaveList* list)
    {
        *list = default;
        try
        {
            if (s_saves is null || s_mods is null)
            {
                return false;
            }
            List<SaveSummary> saves = s_saves.List(s_mods.Found);

            // Every text one after another, and then where each is.
            var text = new List<byte>();
            (int At, int Length) Put(string? from)
            {
                byte[] bytes = Encoding.UTF8.GetBytes(from ?? "");
                text.AddRange(bytes);
                return (text.Count - bytes.Length, bytes.Length);
            }
            var texts = saves.Select(s => (Folder: Put(s.Folder), Name: Put(s.Name), When: Put(s.When.ToLocalTime().ToString("yyyy-MM-dd HH:mm")),
                Problem: Put(s.Problem), Note: Put(s.Note))).ToArray();
            s_saveText = GC.AllocateUninitializedArray<byte>(text.Count + 1, pinned: true);
            text.CopyTo(s_saveText);
            s_saveInfos = GC.AllocateArray<SaveInfo>(saves.Count + 1, pinned: true);
            byte* start = (byte*)Unsafe.AsPointer(ref s_saveText[0]);
            for (int i = 0; i < saves.Count; ++i)
            {
                s_saveInfos[i] = new SaveInfo
                {
                    Folder = start + texts[i].Folder.At,
                    FolderLength = texts[i].Folder.Length,
                    Older = saves[i].Older,
                    Name = start + texts[i].Name.At,
                    NameLength = texts[i].Name.Length,
                    When = start + texts[i].When.At,
                    WhenLength = texts[i].When.Length,
                    Problem = start + texts[i].Problem.At,
                    ProblemLength = texts[i].Problem.Length,
                    Note = start + texts[i].Note.At,
                    NoteLength = texts[i].Note.Length,
                };
            }
            list->Saves = (SaveInfo*)Unsafe.AsPointer(ref s_saveInfos[0]);
            list->Count = saves.Count;
            return true;
        }
        catch (Exception e)
        {
            Complain("the saves cannot be listed", e);
            return false;
        }
    }

    [UnmanagedCallersOnly]
    private static int SaveNew(byte* name, int nameLength, byte* folder, int capacity)
    {
        try
        {
            string? found = s_saves?.NewFolder(Encoding.UTF8.GetString(name, nameLength));
            return found is not null && Encoding.UTF8.TryGetBytes(found, new Span<byte>(folder, capacity), out int written) ? written : 0;
        }
        catch (Exception e)
        {
            Complain("a new universe has no folder", e);
            return 0;
        }
    }

    [UnmanagedCallersOnly]
    private static int SaveWrite(Wire.SimStep* now, byte* folder, int folderLength, byte* name, int nameLength)
    {
        try
        {
            if (s_saves is null || s_sim is null)
            {
                return -1;
            }
            if (s_sim.Save(now, Encoding.UTF8.GetString(name, nameLength)) is not { } document)
            {
                return -2;
            }
            string where = Encoding.UTF8.GetString(folder, folderLength);
            s_saves.Write(where, document);
            Engine.Log(LogLevel.Info, "saves: ", $"saved {document.Name} to {where}, at step {document.Step}");
            return 0;
        }
        catch (Exception e)
        {
            Complain("the game was not saved", e);
            return -1;
        }
    }

    [UnmanagedCallersOnly]
    private static bool SaveRead(byte* folder, int folderLength, int older)
    {
        try
        {
            s_pending = null;
            if (s_saves is null || s_mods is null || folderLength == 0)
            {
                return false;
            }
            string where = Encoding.UTF8.GetString(folder, folderLength);
            s_pending = s_saves.Read(where, older, s_mods.Found);
            Engine.Log(LogLevel.Info, "saves: ", $"loading {s_pending.Name} from {where}, at step {s_pending.Step}");
            return true;
        }
        catch (Exception e)
        {
            Complain("the save cannot be loaded", e);
            return false;
        }
    }

    [UnmanagedCallersOnly]
    private static bool SaveDelete(byte* folder, int folderLength)
    {
        try
        {
            string where = Encoding.UTF8.GetString(folder, folderLength);
            s_saves?.Delete(where);
            Engine.Log(LogLevel.Info, "saves: ", $"deleted {where}");
            return s_saves is not null;
        }
        catch (Exception e)
        {
            Complain("the save cannot be deleted", e);
            return false;
        }
    }

    // A file that will not be written or read is no reason to stop the game.
    private static void Complain(string what, Exception e) => Engine.Log(LogLevel.Error, "saves: ", $"{what}: {e.Message}");

    [UnmanagedCallersOnly]
    private static int Shutdown()
    {
        try
        {
            s_client = null;
            s_sim = null;
            s_saves = null;
            s_pending = null;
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
