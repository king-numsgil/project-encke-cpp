namespace Encke;

/// <summary>
/// What a <see cref="DisplayCanvas.Rectangle"/> is filled with: a <see cref="Colour"/>, which
/// can be given as it is, or a <see cref="Gradient"/>.
/// </summary>
public readonly struct Fill
{
    internal Fill(Colour from, Colour to, float angle)
    {
        From = from;
        To = to;
        Angle = angle;
    }

    internal Colour From { get; }
    internal Colour To { get; }

    // Degrees clockwise from straight up, toward To.
    internal float Angle { get; }

    /// <summary>One colour all over.</summary>
    /// <param name="colour">The colour.</param>
    public static implicit operator Fill(Colour colour) => new(colour, colour, 0);
}

/// <summary>
/// Fills that go evenly from one colour to another, edge to edge. They mix as in a paint
/// program or on a web page. To fade something out, go to the same colour
/// <see cref="Colour.WithAlpha"/> 0.
/// </summary>
public static class Gradient
{
    /// <summary>From the top edge to the bottom one.</summary>
    /// <param name="top">The colour at the top.</param>
    /// <param name="bottom">The colour at the bottom.</param>
    public static Fill Vertical(Colour top, Colour bottom) => new(top, bottom, 180);

    /// <summary>From the left edge to the right one.</summary>
    /// <param name="left">The colour at the left.</param>
    /// <param name="right">The colour at the right.</param>
    public static Fill Horizontal(Colour left, Colour right) => new(left, right, 90);

    /// <summary>Any way across. The two corners furthest along it have the two colours.</summary>
    /// <param name="angle">Which way it runs, degrees clockwise from straight up: 90 is to the right, 180 down.</param>
    /// <param name="from">The colour it starts with.</param>
    /// <param name="to">The colour it ends with.</param>
    public static Fill Angled(float angle, Colour from, Colour to) => new(from, to, angle);
}
