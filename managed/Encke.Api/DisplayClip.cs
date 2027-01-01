namespace Encke;

/// <summary>A rectangle by its edges, in a display's units.</summary>
internal readonly record struct Edges(float Left, float Top, float Right, float Bottom)
{
    /// <summary>All of any display, and more.</summary>
    public static readonly Edges Whole = new(0, 0, 1e6f, 1e6f);

    public bool IsEmpty => !(Right > Left && Bottom > Top);

    /// <summary>What two have in common, which may be nothing. Nothing with one that is not finite.</summary>
    public Edges With(in Edges other)
    {
        if (!float.IsFinite(other.Left + other.Top + other.Right + other.Bottom))
        {
            return default;
        }
        var common = new Edges(Math.Max(Left, other.Left), Math.Max(Top, other.Top), Math.Min(Right, other.Right), Math.Min(Bottom, other.Bottom));
        return common.IsEmpty ? default : common;
    }
}

/// <summary>
/// A clip that holds until it is disposed of, which a <c>using</c> does by itself at the end of
/// its braces. From <see cref="DisplayCanvas.Clip"/>.
/// </summary>
public readonly struct DisplayClip : IDisposable
{
    private readonly DisplayCanvas? _canvas;
    private readonly Edges _before;

    internal DisplayClip(DisplayCanvas canvas, in Edges before)
    {
        _canvas = canvas;
        _before = before;
    }

    /// <summary>Goes back to what could be drawn on before it.</summary>
    public void Dispose() => _canvas?.SetClip(_before);
}
