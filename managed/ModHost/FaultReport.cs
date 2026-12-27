using System.Collections;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;

namespace Encke.ModHost;

/// <summary>
/// All that .NET can say of an exception that stops the game, as text. The
/// engine adds its own state and the log, and writes the file.
/// </summary>
internal sealed class FaultReport
{
    // Of what a page drew before it threw, the end is what matters.
    private const int DrawnLines = 40;

    private readonly StringBuilder _text = new();

    /// <param name="what">What was being done, such as "drawing the page base:flight on pilot_mfd_centre".</param>
    /// <param name="mod">The mod at fault, by id and version, or null if it is ModHost itself.</param>
    /// <param name="e">What was thrown.</param>
    public FaultReport(string what, string? mod, Exception e)
    {
        Exception cause = Unwrap(e);
        _text.AppendLine($"{cause.GetType().FullName}: {cause.Message}");
        _text.AppendLine($"while {what}");
        _text.AppendLine($"mod: {mod ?? "none; ModHost's own"}");
        Section("exception");
        AppendException(cause);
    }

    public FaultReport Section(string title)
    {
        _text.AppendLine().AppendLine($"-- {title} --");
        return this;
    }

    public FaultReport Line(string line)
    {
        _text.AppendLine(line);
        return this;
    }

    /// <summary>The ship's readings, both, one to a line.</summary>
    public FaultReport Ship(in ShipInstruments ship)
    {
        Section("ship's readings, live and held");
        foreach (PropertyInfo property in typeof(ShipReadings).GetProperties())
        {
            Line($"{property.Name}: {property.GetValue(ship.Live)}, {property.GetValue(ship.Held)}");
        }
        return this;
    }

    /// <summary>What each display shows, and what the one at fault had drawn.</summary>
    public FaultReport Displays(DisplayBoard board, DisplayState? at)
    {
        Section("displays");
        foreach (DisplayState display in board.Displays)
        {
            Line($"{display.Name}: {board.Showing(display)?.FullName ?? "blank"}{(display == at ? "   <- here" : "")}");
        }
        Line($"pages: {string.Join(", ", board.Pages.Select(p => p.FullName))}");
        if (at is not null)
        {
            List<string> drawn = [.. at.Canvas.Describe()];
            Section($"drawn on {at.Name} before it threw: {drawn.Count}{(drawn.Count > DrawnLines ? $", the last {DrawnLines}" : "")}");
            foreach (string command in drawn.TakeLast(DrawnLines))
            {
                Line(command);
            }
        }
        return this;
    }

    /// <summary>Every mod with its version and DLL, in load order.</summary>
    public FaultReport Mods(IEnumerable<FoundMod> mods)
    {
        Section("mods, in load order");
        foreach (FoundMod mod in mods)
        {
            Line($"{mod.Id} {mod.Manifest.Version} ({mod.Manifest.Name}), {(mod.Assembly is { } a ? $"{mod.Manifest.Assembly}, for Encke {mod.Manifest.Encke}" : "no code")}");
        }
        return this;
    }

    public override string ToString()
    {
        Section(".NET");
        Line($"runtime: {RuntimeInformation.FrameworkDescription}, {RuntimeInformation.RuntimeIdentifier}");
        Line($"system: {RuntimeInformation.OSDescription}");
        Line($"Encke.Api: {typeof(IMod).Assembly.GetName().Version!.ToString(3)}");
        Line($"heap: {GC.GetTotalMemory(false) / 1024} KiB; collections: {GC.CollectionCount(0)}, {GC.CollectionCount(1)}, {GC.CollectionCount(2)}");
        return _text.ToString().TrimEnd();
    }

    /// <summary>A constructor's exception comes wrapped by the reflection that called it.</summary>
    public static Exception Unwrap(Exception e) => e is TargetInvocationException { InnerException: { } inner } ? inner : e;

    // ToString() has the stacks and the inner exceptions, with source lines
    // where a mod ships its .pdb, but nothing of Data or HResult.
    private void AppendException(Exception e)
    {
        Line(e.ToString());
        for (Exception? at = e; at is not null; at = at.InnerException)
        {
            Line($"{at.GetType().Name}: HResult 0x{at.HResult:x8}");
            foreach (DictionaryEntry entry in at.Data)
            {
                Line($"    {entry.Key} = {entry.Value}");
            }
        }
    }
}
