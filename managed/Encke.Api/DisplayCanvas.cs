using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;
using Encke.Wire;

namespace Encke;

/// <summary>Which part of a line of text is put at the position given for it.</summary>
public enum TextAlign
{
    /// <summary>Its left end: the text runs to the right of it.</summary>
    Left = 0,

    /// <summary>Its middle.</summary>
    Centre = 1,

    /// <summary>Its right end: the text ends there. Use it for numbers in a column.</summary>
    Right = 2,
}

/// <summary>A rectangle to press: a knob and the position to turn it to, or, without a knob, a page to show.</summary>
internal readonly record struct TouchArea(float X, float Y, float Width, float Height, Knob? Knob, int Index)
{
    public bool Has(float x, float y) => x >= X && x < X + Width && y >= Y && y < Y + Height;
}

/// <summary>
/// What a display page draws on. It starts empty every frame, and what is drawn
/// later covers what was drawn before.
/// </summary>
/// <remarks>
/// <para>
/// Positions start at the top left corner, x to the right and y down. A page
/// has <see cref="Width"/> by <see cref="Height"/> units to draw on, whatever the
/// display's resolution. Under it are the tabs, which cover what reaches there.
/// </para>
/// <para>
/// Angles are in degrees, clockwise from straight up, as on a clock. A shape
/// with a position that is not a finite number is not drawn.
/// </para>
/// </remarks>
public sealed unsafe class DisplayCanvas
{
    // Pinned, so that the engine can read them after the call: it draws once
    // every page is done.
    private DrawCommand[] _commands = GC.AllocateUninitializedArray<DrawCommand>(64, pinned: true);
    private byte[] _text = GC.AllocateUninitializedArray<byte>(1024, pinned: true);
    private int _commandCount;
    private int _textLength;
    private Colour _back;
    private Edges _clip = Edges.Whole;

    // What can be touched, those drawn later over those before.
    private readonly List<TouchArea> _touch = [];

    internal DisplayCanvas(float width, float height, IReadOnlyList<Knob>? knobs = null)
    {
        Width = width;
        Height = height;
        Knobs = knobs ?? [];
    }

    /// <summary>Where the player points on it, or null.</summary>
    internal (float X, float Y)? Pointer { get; set; }

    /// <summary>
    /// The display's width in its units, by its proportions: 512 for a square
    /// one, 768 for the Vera Rubin's centre ones and 486 for those beside them.
    /// </summary>
    public float Width { get; }

    /// <summary>
    /// How much of the display's height a page has: 460 of its 512 units, the
    /// rest being the tabs', and on a panel without tabs all 512.
    /// </summary>
    public float Height { get; }

    /// <summary>The knobs that a panel is for, in the order of the ship's plan. Empty on a display.</summary>
    public IReadOnlyList<Knob> Knobs { get; }

    /// <summary>
    /// Removes everything drawn so far, with what could be touched, and fills
    /// the display with <paramref name="colour"/>, all of it, whatever the
    /// <see cref="Clip"/>. It is black without.
    /// </summary>
    /// <param name="colour">The colour of an empty display.</param>
    public void Clear(Colour colour)
    {
        _commandCount = 0;
        _textLength = 0;
        _touch.Clear();
        _back = colour;
        if (_clip != Edges.Whole)
        {
            AddClip();
        }
    }

    /// <summary>
    /// Limits what follows to a rectangle: what reaches out of it is cut off, and can be
    /// touched only inside. It holds until what this returns is disposed of, so write
    /// <c>using (canvas.Clip(...)) { }</c> and draw between the braces.
    /// </summary>
    /// <remarks>One inside another leaves what both have in common. Its edges are on the display's pixels, and not rounded.</remarks>
    /// <param name="x">Its left edge.</param>
    /// <param name="y">Its top edge.</param>
    /// <param name="width">How far it reaches to the right.</param>
    /// <param name="height">How far it reaches down.</param>
    /// <returns>What to dispose of to end it.</returns>
    public DisplayClip Clip(float x, float y, float width, float height)
    {
        Edges before = _clip;
        SetClip(before.With(Box(x, y, width, height)));
        return new DisplayClip(this, before);
    }

    /// <summary>Limits what follows to this, whatever it was before.</summary>
    internal void SetClip(in Edges clip)
    {
        if (clip != _clip)
        {
            _clip = clip;
            AddClip();
        }
    }

    /// <summary>
    /// Makes a rectangle something to press: it turns a knob to a position. It
    /// draws nothing; draw the button yourself, brighter while it is pointed at.
    /// </summary>
    /// <remarks>
    /// Only the player in the seat the display is at can press it. Fingers are
    /// not exact: make it 2 cm or more each way, and leave a gap to the next. Where
    /// two overlap, the later one is pressed.
    /// </remarks>
    /// <param name="x">Its left edge.</param>
    /// <param name="y">Its top edge.</param>
    /// <param name="width">How far it reaches to the right.</param>
    /// <param name="height">How far it reaches down.</param>
    /// <param name="knob">What it turns: one of <see cref="Knobs"/>, or from <see cref="ShipInstruments.Knob"/>.</param>
    /// <param name="position">What to, one of the knob's <see cref="Knob.Positions"/>.</param>
    /// <returns>Whether the player points at it now.</returns>
    /// <exception cref="ArgumentException">The knob has no such position.</exception>
    public bool Touch(float x, float y, float width, float height, Knob knob, string position)
    {
        ArgumentNullException.ThrowIfNull(knob);
        ArgumentNullException.ThrowIfNull(position);
        int index = knob.Find(position);
        return index >= 0
            ? AddTouch(new TouchArea(x, y, width, height, knob, index))
            : throw new ArgumentException($"the knob {knob.Name} has no position \"{position}\"; it has {string.Join(", ", knob.Positions)}", nameof(position));
    }

    /// <summary>The same for a page to show on the display itself, by its place among the board's.</summary>
    internal bool TouchPage(float x, float y, float width, float height, int page) => AddTouch(new TouchArea(x, y, width, height, null, page));

    /// <summary>What is pressed there, or null.</summary>
    internal TouchArea? At(float x, float y)
    {
        for (int i = _touch.Count - 1; i >= 0; --i)
        {
            if (_touch[i].Has(x, y))
            {
                return _touch[i];
            }
        }
        return null;
    }

    private bool AddTouch(TouchArea area)
    {
        if (_clip != Edges.Whole)
        {
            Edges seen = _clip.With(new Edges(area.X, area.Y, area.X + area.Width, area.Y + area.Height));
            if (seen.IsEmpty)
            {
                return false;
            }
            area = area with { X = seen.Left, Y = seen.Top, Width = seen.Right - seen.Left, Height = seen.Bottom - seen.Top };
        }
        _touch.Add(area);
        return Pointer is { } at && area.Has(at.X, at.Y);
    }

    /// <summary>Draws a straight line.</summary>
    /// <param name="x0">Where it starts.</param>
    /// <param name="y0">Where it starts.</param>
    /// <param name="x1">Where it ends.</param>
    /// <param name="y1">Where it ends.</param>
    /// <param name="width">Its width, half to either side.</param>
    /// <param name="colour">Its colour.</param>
    public void Line(float x0, float y0, float x1, float y1, float width, Colour colour) =>
        Add(new DrawCommand { Kind = DrawKind.Line, X0 = x0, Y0 = y0, X1 = x1, Y1 = y1, Size = width, Colour = colour.Packed });

    /// <summary>Fills a rectangle. A negative width or height reaches left or up instead, which suits a bar about a middle.</summary>
    /// <param name="x">Its left edge.</param>
    /// <param name="y">Its top edge.</param>
    /// <param name="width">How far it reaches to the right.</param>
    /// <param name="height">How far it reaches down.</param>
    /// <param name="fill">Its colour, or a <see cref="Gradient"/>.</param>
    /// <param name="radius">Of its corners. 0 is square, and half its shorter side, or more, makes round ends.</param>
    public void Rectangle(float x, float y, float width, float height, Fill fill, float radius = 0) =>
        AddBox(x, y, width, height, new DrawCommand
        {
            Kind = DrawKind.Rectangle,
            Colour = fill.From.Packed,
            ColourTo = fill.To.Packed,
            From = fill.Angle,
            Radius = radius,
        });

    /// <summary>
    /// Draws a picture, stretched over a rectangle. Nothing while it is still loading. To keep its
    /// proportions, work one side out from its <see cref="DisplayImage.Width"/> and
    /// <see cref="DisplayImage.Height"/>.
    /// </summary>
    /// <param name="x">Its left edge.</param>
    /// <param name="y">Its top edge.</param>
    /// <param name="width">How far it reaches to the right.</param>
    /// <param name="height">How far it reaches down.</param>
    /// <param name="image">The picture, from <see cref="Displays.LoadImage"/>.</param>
    /// <param name="radius">Of its corners, as for <see cref="Rectangle"/>.</param>
    /// <param name="tint">
    /// A colour to multiply it with, which makes a white picture that colour, and whose opacity
    /// fades it. Without, it is as it was painted.
    /// </param>
    public void Image(float x, float y, float width, float height, DisplayImage image, float radius = 0, Colour? tint = null)
    {
        ArgumentNullException.ThrowIfNull(image);
        AddBox(x, y, width, height, new DrawCommand
        {
            Kind = DrawKind.Image,
            Colour = (tint ?? new Colour(255, 255, 255)).Packed,
            Radius = radius,
            Image = image.Number,
        });
    }

    /// <summary>Draws the edge of a rectangle.</summary>
    /// <param name="x">Its left edge.</param>
    /// <param name="y">Its top edge.</param>
    /// <param name="width">How far it reaches to the right.</param>
    /// <param name="height">How far it reaches down.</param>
    /// <param name="lineWidth">The width of the edge, all of it inside the rectangle.</param>
    /// <param name="colour">Its colour.</param>
    /// <param name="radius">Of its corners on the outside, as for <see cref="Rectangle"/>: the same for both, and it fits round one.</param>
    public void Outline(float x, float y, float width, float height, float lineWidth, Colour colour, float radius = 0) =>
        AddBox(x, y, width, height, new DrawCommand { Kind = DrawKind.Outline, Size = lineWidth, Colour = colour.Packed, Radius = radius });

    /// <summary>Draws part of a circle, or all of it from 0 to 360.</summary>
    /// <param name="x">Its centre.</param>
    /// <param name="y">Its centre.</param>
    /// <param name="radius">From the centre to the middle of the line.</param>
    /// <param name="from">Where it starts, degrees clockwise from straight up.</param>
    /// <param name="to">Where it ends. Less than <paramref name="from"/> goes the other way about.</param>
    /// <param name="lineWidth">The width of the line.</param>
    /// <param name="colour">Its colour.</param>
    public void Arc(float x, float y, float radius, float from, float to, float lineWidth, Colour colour) =>
        Add(new DrawCommand { Kind = DrawKind.Arc, X0 = x, Y0 = y, X1 = radius, From = from, To = to, Size = lineWidth, Colour = colour.Packed });

    /// <summary>Writes one line of text, in the displays' one font.</summary>
    /// <param name="x">Where the part of it named by <paramref name="align"/> goes.</param>
    /// <param name="y">The top of the line.</param>
    /// <param name="text">What to write. Only the characters of a US keyboard are sure to be in the font.</param>
    /// <param name="height">How high the line is, 4 to 512, rounded to a whole number.</param>
    /// <param name="colour">Its colour.</param>
    /// <param name="align">Which part of the line is at <paramref name="x"/>.</param>
    /// <exception cref="ArgumentOutOfRangeException">The height is out of its range.</exception>
    public void Text(float x, float y, string text, float height, Colour colour, TextAlign align = TextAlign.Left)
    {
        ArgumentNullException.ThrowIfNull(text);
        AddText(x, y, text, height, colour, align);
    }

    /// <summary>
    /// The same for text put together on the spot, <c>$"{speed:F1} m/s"</c>,
    /// without the garbage that a string would leave. The compiler chooses this
    /// one by itself.
    /// </summary>
    /// <param name="x">Where the part of it named by <paramref name="align"/> goes.</param>
    /// <param name="y">The top of the line.</param>
    /// <param name="text">What to write. Only the characters of a US keyboard are sure to be in the font.</param>
    /// <param name="height">How high the line is, 4 to 512, rounded to a whole number.</param>
    /// <param name="colour">Its colour.</param>
    /// <param name="align">Which part of the line is at <paramref name="x"/>.</param>
    /// <exception cref="ArgumentOutOfRangeException">The height is out of its range.</exception>
    public void Text(float x, float y, ref DefaultInterpolatedStringHandler text, float height, Colour colour, TextAlign align = TextAlign.Left)
    {
        AddText(x, y, text.Text, height, colour, align);
        // Hands back the buffer it borrowed.
        text.Clear();
    }

    /// <summary>Empties it for another page.</summary>
    internal void Begin()
    {
        _clip = Edges.Whole;
        Clear(new Colour(0, 0, 0));
    }

    /// <summary>What was drawn, for the engine. Valid until the next <see cref="Begin"/>.</summary>
    internal void Finish(DisplayFrame* frame)
    {
        frame->Commands = (DrawCommand*)Unsafe.AsPointer(ref MemoryMarshal.GetArrayDataReference(_commands));
        frame->Text = (byte*)Unsafe.AsPointer(ref MemoryMarshal.GetArrayDataReference(_text));
        frame->CommandCount = _commandCount;
        frame->TextLength = _textLength;
        frame->Back = _back.Packed;
    }

    /// <summary>What has been drawn, in words, the last of it last: how far a page got before it threw.</summary>
    internal IEnumerable<string> Describe()
    {
        for (int i = 0; i < _commandCount; ++i)
        {
            DrawCommand c = _commands[i];
            string where = $"({c.X0}, {c.Y0})";
            string what = c.Kind switch
            {
                DrawKind.Text => $"\"{Encoding.UTF8.GetString(_text, c.TextStart, c.TextLength)}\" at {where}, {c.Size} high, {c.Align}",
                DrawKind.Arc => $"about {where}, radius {c.X1}, {c.From} to {c.To} degrees",
                _ => $"{where} to ({c.X1}, {c.Y1})",
            };
            yield return $"{c.Kind} {what}";
        }
    }

    private static Edges Box(float x, float y, float width, float height) =>
        new(Math.Min(x, x + width), Math.Min(y, y + height), Math.Max(x, x + width), Math.Max(y, y + height));

    private void AddBox(float x, float y, float width, float height, DrawCommand command)
    {
        (command.X0, command.Y0, command.X1, command.Y1) = Box(x, y, width, height);
        Add(command);
    }

    // In place of one before it under which nothing was drawn.
    private void AddClip()
    {
        if (_commandCount > 0 && _commands[_commandCount - 1].Kind == DrawKind.Clip)
        {
            --_commandCount;
        }
        Add(new DrawCommand { Kind = DrawKind.Clip, X0 = _clip.Left, Y0 = _clip.Top, X1 = _clip.Right, Y1 = _clip.Bottom });
    }

    internal void AddText(float x, float y, ReadOnlySpan<char> text, float height, Colour colour, TextAlign align)
    {
        // Every height has to be drawn into the font's image first, so an
        // endless choice of them would fill it. Written so that NaN fails.
        if (!(height is >= 4 and <= 512))
        {
            throw new ArgumentOutOfRangeException(nameof(height), height, "text is 4 to 512 units high");
        }

        int most = Encoding.UTF8.GetMaxByteCount(text.Length);
        if (_textLength + most > _text.Length)
        {
            byte[] larger = GC.AllocateUninitializedArray<byte>(Math.Max(_text.Length * 2, _textLength + most), pinned: true);
            _text.AsSpan(0, _textLength).CopyTo(larger);
            _text = larger;
        }
        int length = Encoding.UTF8.GetBytes(text, _text.AsSpan(_textLength));
        Add(new DrawCommand
        {
            Kind = DrawKind.Text,
            X0 = x,
            Y0 = y,
            Size = MathF.Round(height),
            Colour = colour.Packed,
            Align = (Wire.TextAlign)align,
            TextStart = _textLength,
            TextLength = length,
        });
        _textLength += length;
    }

    private void Add(in DrawCommand command)
    {
        if (_commandCount == _commands.Length)
        {
            DrawCommand[] larger = GC.AllocateUninitializedArray<DrawCommand>(_commands.Length * 2, pinned: true);
            _commands.CopyTo(larger, 0);
            _commands = larger;
        }
        _commands[_commandCount++] = command;
    }
}
