namespace Encke;

/// <summary>How wide or how high a block of a <see cref="DisplayLayout"/> is. A plain number is that many units.</summary>
public readonly record struct BlockSize
{
    internal enum Kind : byte
    {
        Fit,
        Units,
        Share,
    }

    private BlockSize(Kind how, float value)
    {
        How = how;
        Value = value;
    }

    internal Kind How { get; }
    internal float Value { get; }

    /// <summary>
    /// What its content takes. In a row it gets no wider than there is room for, so that text
    /// wraps, and the blocks after it may be left with nothing.
    /// </summary>
    public static BlockSize Fit => default;

    /// <summary>What the others leave. Several share it evenly. Across the way the blocks go, all there is.</summary>
    public static BlockSize Fill => Share(1);

    /// <summary>As <see cref="Fill"/>, for a part that is not the same as the others': one of 2 gets twice what one of 1 does.</summary>
    /// <param name="parts">How many parts, over 0.</param>
    /// <exception cref="ArgumentOutOfRangeException">That is no number over 0.</exception>
    public static BlockSize Share(float parts) => parts > 0 && float.IsFinite(parts)
        ? new BlockSize(Kind.Share, parts)
        : throw new ArgumentOutOfRangeException(nameof(parts), parts, "a share is a number over 0");

    /// <summary>So many of the display's units, whatever is in it.</summary>
    /// <param name="units">How many, 0 or more.</param>
    /// <exception cref="ArgumentOutOfRangeException">That is no number from 0 up.</exception>
    public static implicit operator BlockSize(float units) => units >= 0 && float.IsFinite(units)
        ? new BlockSize(Kind.Units, units)
        : throw new ArgumentOutOfRangeException(nameof(units), units, "a size is a number from 0 up");
}

/// <summary>Room inside the edges of a block, in units. A plain number is the same on every side.</summary>
/// <param name="Left">At the left.</param>
/// <param name="Top">At the top.</param>
/// <param name="Right">At the right.</param>
/// <param name="Bottom">At the bottom.</param>
public readonly record struct Sides(float Left, float Top, float Right, float Bottom)
{
    /// <summary>The same at the left as at the right, and at the top as at the bottom.</summary>
    /// <param name="across">At the left and the right.</param>
    /// <param name="down">At the top and the bottom.</param>
    public Sides(float across, float down) : this(across, down, across, down)
    {
    }

    internal float Across => Left + Right;
    internal float Down => Top + Bottom;

    /// <summary>The same on every side.</summary>
    /// <param name="all">How much.</param>
    public static implicit operator Sides(float all) => new(all, all, all, all);
}

/// <summary>Where blocks go in a room that is larger than they are.</summary>
public enum BlockAlign
{
    /// <summary>At its left, or its top.</summary>
    Start,

    /// <summary>In its middle.</summary>
    Centre,

    /// <summary>At its right, or its bottom.</summary>
    End,
}

/// <summary>What is drawn behind what is in a block. Nothing by default.</summary>
/// <param name="Fill">What it is filled with, or null for nothing.</param>
/// <param name="Line">The colour of a line round it, or null for none.</param>
/// <param name="Radius">Of its corners, as for <see cref="DisplayCanvas.Rectangle"/>.</param>
/// <param name="LineWidth">How wide the line is.</param>
public readonly record struct BlockLook(Fill? Fill = null, Colour? Line = null, float Radius = 0, float LineWidth = 2);

/// <summary>
/// What the parts of a <see cref="DisplayLayout"/> look like: a brand, for all of a mod's
/// pages. Make one as the mod starts and keep it.
/// </summary>
public sealed record LayoutStyle
{
    /// <summary>What everything is written in, or null for the displays' own font.</summary>
    public DisplayFont? Font { get; init; }

    /// <summary>How high a line of text is, unless it says otherwise, and the label of a button.</summary>
    public float TextHeight { get; init; } = 26;

    /// <summary>Of text, unless it says otherwise.</summary>
    public Colour Text { get; init; } = new(236, 240, 244);

    /// <summary>Of a list's bar, and of what should stand back.</summary>
    public Colour Dim { get; init; } = new(130, 140, 152);

    /// <summary>What buttons and cards are filled with.</summary>
    public Fill Surface { get; init; } = new Colour(26, 31, 38);

    /// <summary>What a button is filled with while it is pointed at.</summary>
    public Fill Raised { get; init; } = new Colour(44, 52, 63);

    /// <summary>
    /// What a button is filled with while its knob stands where it turns it. Not too bright:
    /// a display glows, and letters on it wash out.
    /// </summary>
    public Fill Accent { get; init; } = new Colour(24, 96, 122);

    /// <summary>Of a label on <see cref="Accent"/>.</summary>
    public Colour OnAccent { get; init; } = new(255, 255, 255);

    /// <summary>Of the line round buttons and cards, or null for none.</summary>
    public Colour? Line { get; init; }

    /// <summary>Of the corners of buttons and cards.</summary>
    public float Radius { get; init; } = 10;

    /// <summary>Between the edge of a card and what is in it.</summary>
    public Sides CardPadding { get; init; } = 16;

    /// <summary>
    /// Between the edge of a button and its label. Fingers are not exact: on a front seat's
    /// display 51 units are 2 cm.
    /// </summary>
    public Sides ButtonPadding { get; init; } = new(18, 13);
}

/// <summary>Something that a page draws itself, in the place that a <see cref="DisplayLayout"/> finds for it.</summary>
public interface IDisplayPart
{
    /// <summary>Draws it.</summary>
    /// <param name="canvas">What to draw on. Nothing keeps it from drawing outside its place.</param>
    /// <param name="x">The left edge of its place.</param>
    /// <param name="y">The top edge.</param>
    /// <param name="width">How wide its place is.</param>
    /// <param name="height">How high it is.</param>
    void Draw(DisplayCanvas canvas, float x, float y, float width, float height);
}
