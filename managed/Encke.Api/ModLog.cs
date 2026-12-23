using Encke.Wire;

namespace Encke;

/// <summary>
/// Writes lines to the game's log, which goes to its standard error. Each
/// starts with the mod's id. Safe to use from any thread.
/// </summary>
/// <remarks>
/// A line is cut at about a thousand characters. A message of several lines is
/// written as several. Building the message allocates, so do not log every
/// frame.
/// </remarks>
public sealed class ModLog
{
    private readonly string _prefix;

    internal ModLog(string id) => _prefix = $"[{id}] ";

    /// <summary>Logs what happened, for whoever reads the log.</summary>
    /// <param name="message">The text. Braces and percent signs mean nothing special.</param>
    public void Info(string message) => Write(LogLevel.Info, message);

    /// <summary>Logs that something is off, though the game carries on.</summary>
    /// <param name="message">The text. Braces and percent signs mean nothing special.</param>
    public void Warn(string message) => Write(LogLevel.Warn, message);

    /// <summary>Logs that something failed. It does not stop the game; throwing does.</summary>
    /// <param name="message">The text. Braces and percent signs mean nothing special.</param>
    public void Error(string message) => Write(LogLevel.Error, message);

    private void Write(LogLevel level, string message)
    {
        ArgumentNullException.ThrowIfNull(message);
        Engine.Log(level, _prefix, message);
    }
}
