using System.Text;

namespace Encke;

/// <summary>
/// What pages write in, from <see cref="Displays.LoadFont"/>. Where none is given, they write in
/// the displays' own, ProggyForever, whose characters are all as wide.
/// </summary>
public sealed class DisplayFont
{
    private const int Plain = 128;

    // Each character's step over the height of the line, asked of the engine once. 0 is not
    // known yet.
    private readonly float[] _plain = new float[Plain];
    private readonly Dictionary<int, float> _others = [];

    internal DisplayFont(int number) => Number = number;

    /// <summary>The one that pages write in unless they name another.</summary>
    internal static DisplayFont Standard { get; } = new(0);

    /// <summary>What the engine knows it by.</summary>
    internal int Number { get; }

    /// <summary>How many texels high a line comes out, as paint::Fonts::letter rounds it.</summary>
    /// <param name="height">In units.</param>
    /// <param name="scale">Texels to a unit.</param>
    internal static int Texels(float height, float scale) => Math.Max(1, (int)MathF.Round(MathF.Round(height) * scale, MidpointRounding.AwayFromZero));

    /// <summary>
    /// How far a character moves the pen, in texels. The engine rounds it to whole ones as it
    /// draws, and this has to come to the same.
    /// </summary>
    /// <param name="character">The character.</param>
    /// <param name="line">How many texels high the line is.</param>
    internal int StepOf(Rune character, int line) => (int)MathF.Round(Share(character.Value) * line, MidpointRounding.AwayFromZero);

    /// <summary>How wide a text is on one line, in texels.</summary>
    /// <param name="text">The text.</param>
    /// <param name="line">How many texels high the line is.</param>
    internal int WidthOf(ReadOnlySpan<char> text, int line)
    {
        int width = 0;
        foreach (Rune character in text.EnumerateRunes())
        {
            width += StepOf(character, line);
        }
        return width;
    }

    /// <summary>
    /// Finds where a line of a text ends: at a line break, or before the word that would reach
    /// too far. A word that is too long by itself is broken anywhere.
    /// </summary>
    /// <param name="text">What is left of the text, which is not empty.</param>
    /// <param name="line">How many texels high the line is.</param>
    /// <param name="most">How many wide it may be.</param>
    /// <returns>How many characters the line has, and with how many of them the next begins.</returns>
    internal (int Length, int Next) Break(ReadOnlySpan<char> text, int line, int most)
    {
        int width = 0;
        int at = 0;

        // The last space it could end at, and what comes after.
        int end = -1;
        int next = 0;
        bool space = false;
        foreach (Rune character in text.EnumerateRunes())
        {
            if (character.Value == '\n')
            {
                return (at, at + 1);
            }
            width += StepOf(character, line);
            if (character.Value == ' ')
            {
                // Spaces may reach past the edge, where nobody sees them.
                end = space ? end : at;
                next = at + 1;
                space = true;
            }
            else
            {
                if (width > most && at > 0)
                {
                    return end >= 0 ? (end, next) : (at, at);
                }
                space = false;
            }
            at += character.Utf16SequenceLength;
        }
        return (text.Length, text.Length);
    }

    private float Share(int character)
    {
        if (character < Plain)
        {
            ref float known = ref _plain[character];
            return known != 0 ? known : known = Engine.FontStep(Number, (uint)character);
        }
        if (!_others.TryGetValue(character, out float share))
        {
            share = Engine.FontStep(Number, (uint)character);
            _others.Add(character, share);
        }
        return share;
    }
}
