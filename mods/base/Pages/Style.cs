namespace Encke.Base.Pages;

/// <summary>
/// The colours and sizes that the game's pages share, so that they look like
/// one ship's. Sizes are in a display's units: a page has 460 of them down, over
/// the tabs.
/// </summary>
internal static class Style
{
    public static readonly Colour Text = new(195, 249, 255);
    public static readonly Colour Dim = new(110, 150, 158);

    /// <summary>For what is not there yet: darker than <see cref="Dim"/>, which is only quiet.</summary>
    public static readonly Colour Absent = new(52, 72, 77);
    public static readonly Colour Warning = new(255, 158, 63);
    public static readonly Colour Danger = new(255, 84, 72);
    public static readonly Colour Good = new(108, 255, 124);
    public static readonly Colour Back = new(4, 10, 12);

    /// <summary>Left free on every side.</summary>
    public const float Margin = 28;

    /// <summary>The height of the one figure that a page is about.</summary>
    public const float FigureHeight = 64;

    /// <summary>The height of a page's title.</summary>
    public const float TitleHeight = 40;

    /// <summary>The height of a label or a number.</summary>
    public const float TextHeight = 38;

    /// <summary>The height of the unit after a number.</summary>
    public const float UnitHeight = 26;

    /// <summary>From the top of one row to the top of the next.</summary>
    public const float Row = 48;
}
