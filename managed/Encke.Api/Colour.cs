namespace Encke;

/// <summary>A colour in sRGB, the values a paint program or a web page shows.</summary>
/// <param name="R">Red, 0 to 255.</param>
/// <param name="G">Green, 0 to 255.</param>
/// <param name="B">Blue, 0 to 255.</param>
/// <param name="A">Opacity: 0 is invisible, 255 hides what is behind.</param>
public readonly record struct Colour(byte R, byte G, byte B, byte A = 255)
{
    /// <summary>The same colour with another opacity, 0 to 255.</summary>
    public Colour WithAlpha(byte alpha) => this with { A = alpha };

    // The wire's order.
    internal uint Packed => R | ((uint)G << 8) | ((uint)B << 16) | ((uint)A << 24);
}
