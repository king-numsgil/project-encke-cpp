using System.Runtime.CompilerServices;
using System.Text;

namespace Encke;

/// <summary>A block that is open, and takes what is added until it is disposed of, which a <c>using</c> does at the end of its braces.</summary>
public readonly struct LayoutBlock : IDisposable
{
    private readonly DisplayLayout? _layout;
    private readonly int _block;

    internal LayoutBlock(DisplayLayout layout, int block)
    {
        _layout = layout;
        _block = block;
    }

    /// <summary>Ends it. What comes next goes beside it or under it.</summary>
    public void Dispose() => _layout?.Close(_block);
}

/// <summary>
/// Places blocks by itself, from <see cref="DisplayCanvas.Layout"/>. A page says what there is,
/// from the top down, anew every frame:
/// <code>
/// using DisplayLayout ui = canvas.Layout(style, gap: 12, padding: 24);
/// ui.Text("Lights", 40);
/// using (ui.Row(gap: 8))
/// {
///     ui.Toggle(cabin);
///     ui.Toggle(reading);
/// }
/// </code>
/// </summary>
/// <remarks>
/// <para>
/// <see cref="Row"/> puts its blocks beside one another, and <see cref="Column"/>,
/// <see cref="Card"/> and <see cref="Scroll"/> under one another, as the layout itself does.
/// One can be in another, as deep as you like.
/// </para>
/// <para>
/// Without a width, a block is as wide as the column it is in, and in a row as wide as its
/// content. Without a height, it is as high as its content, but for a <see cref="Scroll"/>,
/// which takes what is left. Pictures take their own size. What is too large for its room
/// reaches out of it and is not cut off, except in a <see cref="Scroll"/>.
/// </para>
/// </remarks>
public sealed partial class DisplayLayout : IDisposable
{
    /// <summary>How far a notch of the wheel scrolls a list.</summary>
    internal const float Notch = 64;

    private enum Kind : byte
    {
        Column,
        Row,
        Scroll,
        Space,
        Text,
        Button,
        Image,
        Part,
    }

    // All a block can have: only some of it means something for each kind.
    private struct Block
    {
        public Kind Kind;
        public int Parent;
        public int First;
        public int Last;
        public int Next;

        public BlockSize Wide;
        public BlockSize High;
        public Sides Padding;
        public float Gap;
        public BlockAlign Across;
        public BlockAlign Along;
        public BlockLook Look;

        public int TextStart;
        public int TextLength;
        public DisplayFont? Font;
        public float TextHeight;
        public Colour Colour;
        public TextAlign Align;

        public Knob? Knob;
        public int Position;
        public bool Lit;

        public DisplayImage? Image;
        public IDisplayPart? Part;
        public string? List;

        // What Solve finds. Content is how high all in it is, for a list.
        public float X;
        public float Y;
        public float Width;
        public float Height;
        public float Content;
    }

    private readonly DisplayCanvas _canvas;

    // Both grow, and stay for the next frame. A block always comes after the one it is in.
    private Block[] _blocks = new Block[32];
    private char[] _text = new char[512];
    private int _count;
    private int _textLength;

    private LayoutStyle _style = new();

    // What the next block goes in, or -1 while this is closed.
    private int _open = -1;

    internal DisplayLayout(DisplayCanvas canvas) => _canvas = canvas;

    internal void Begin(LayoutStyle style, float x, float y, float width, float height, float gap, in Sides padding)
    {
        if (_open >= 0)
        {
            throw new InvalidOperationException("another layout is open on this display; write it in a using, which closes it");
        }
        _style = style;
        _count = 0;
        _textLength = 0;
        Add(new Block
        {
            Kind = Kind.Column,
            Wide = Math.Max(0, width),
            High = Math.Max(0, height),
            Padding = padding,
            Gap = gap,
            X = x,
            Y = y,
        });
        _open = 0;
    }

    /// <summary>Forgets one that was never closed.</summary>
    internal void Abandon() => _open = -1;

    /// <summary>Opens a block whose blocks go one under another.</summary>
    /// <param name="gap">Between them.</param>
    /// <param name="padding">Between its edges and them.</param>
    /// <param name="width">How wide it is, or null for the usual.</param>
    /// <param name="height">How high it is, or null for what its content takes.</param>
    /// <param name="across">Where those go that are not as wide as it is.</param>
    /// <param name="along">Where they all go if it is higher than they are.</param>
    /// <param name="look">What is drawn behind them.</param>
    /// <returns>What to dispose of to close it.</returns>
    public LayoutBlock Column(
        float gap = 0, Sides padding = default, BlockSize? width = null, BlockSize? height = null, BlockAlign across = BlockAlign.Start,
        BlockAlign along = BlockAlign.Start, BlockLook look = default) =>
        Open(Kind.Column, gap, padding, width, height, across, along, look);

    /// <summary>Opens a block whose blocks go beside one another, from left to right.</summary>
    /// <param name="gap">Between them.</param>
    /// <param name="padding">Between its edges and them.</param>
    /// <param name="width">How wide it is, or null for the usual.</param>
    /// <param name="height">How high it is, or null for its highest block.</param>
    /// <param name="across">Where those go that are not as high as it is.</param>
    /// <param name="along">Where they all go if it is wider than they are.</param>
    /// <param name="look">What is drawn behind them.</param>
    /// <returns>What to dispose of to close it.</returns>
    public LayoutBlock Row(
        float gap = 0, Sides padding = default, BlockSize? width = null, BlockSize? height = null, BlockAlign across = BlockAlign.Centre,
        BlockAlign along = BlockAlign.Start, BlockLook look = default) =>
        Open(Kind.Row, gap, padding, width, height, across, along, look);

    /// <summary>Opens a column on a card, with the style's filling, line, corners and padding.</summary>
    /// <param name="gap">Between its blocks.</param>
    /// <param name="width">How wide it is, or null for the usual.</param>
    /// <param name="height">How high it is, or null for what its content takes.</param>
    /// <returns>What to dispose of to close it.</returns>
    public LayoutBlock Card(float gap = 0, BlockSize? width = null, BlockSize? height = null) =>
        Open(Kind.Column, gap, _style.CardPadding, width, height, BlockAlign.Start, BlockAlign.Start, new BlockLook(_style.Surface, _style.Line, _style.Radius));

    /// <summary>
    /// Opens a list: a column that can have more in it than there is room for. The wheel
    /// scrolls the one that is pointed at, and there is a bar at its right to press, above
    /// its handle or under it.
    /// </summary>
    /// <remarks>
    /// How far it has been scrolled is part of the ship, as the page on the display is:
    /// everyone aboard sees the same, and it is saved. It goes by the list's name, its page and
    /// the display.
    /// </remarks>
    /// <param name="name">Its own on the page, up to 64 characters. Two of one name scroll together.</param>
    /// <param name="gap">Between its blocks.</param>
    /// <param name="padding">Between its edges and them. The bar's room is beside that.</param>
    /// <param name="width">How wide it is, or null for the usual.</param>
    /// <param name="height">How high it is, or null for <see cref="BlockSize.Fill"/>.</param>
    /// <param name="look">What is drawn behind them.</param>
    /// <returns>What to dispose of to close it.</returns>
    /// <exception cref="ArgumentException">The name is empty or too long.</exception>
    public LayoutBlock Scroll(string name, float gap = 0, Sides padding = default, BlockSize? width = null, BlockSize? height = null, BlockLook look = default)
    {
        ArgumentException.ThrowIfNullOrEmpty(name);
        if (Encoding.UTF8.GetByteCount(name) > PageNameBytes.MostBytes)
        {
            throw new ArgumentException($"the list's name {name} is too long; it can have {PageNameBytes.MostBytes} characters", nameof(name));
        }
        LayoutBlock block = Open(
            Kind.Scroll, gap, padding with { Right = padding.Right + Bar }, width, height ?? BlockSize.Fill, BlockAlign.Start, BlockAlign.Start, look);
        _blocks[_open].List = name;
        return block;
    }

    /// <summary>Leaves room between two blocks, besides the gap. One of <see cref="BlockSize.Fill"/> pushes what follows to the far end.</summary>
    /// <param name="size">How much, the way the blocks go.</param>
    public void Space(BlockSize size)
    {
        bool row = _open >= 0 && _blocks[_open].Kind == Kind.Row;
        Add(new Block { Kind = Kind.Space, Wide = row ? size : 0, High = row ? 0 : size });
    }

    /// <summary>Writes text, on as many lines as it takes. It is broken at spaces, and where it has a <c>\n</c>.</summary>
    /// <param name="text">What to write. Only the characters of a US keyboard are sure to be in the font.</param>
    /// <param name="height">How high a line is, as for <see cref="DisplayCanvas.Text(float, float, string, float, Colour, TextAlign, DisplayFont?)"/>, or null for the style's.</param>
    /// <param name="colour">Its colour, or null for the style's.</param>
    /// <param name="align">Where its lines go in its width.</param>
    /// <param name="font">What to write in, or null for the style's.</param>
    /// <param name="width">How wide it is, or null for the usual.</param>
    /// <exception cref="ArgumentOutOfRangeException">The height is out of its range.</exception>
    public void Text(
        string text, float? height = null, Colour? colour = null, TextAlign align = TextAlign.Left, DisplayFont? font = null, BlockSize? width = null)
    {
        ArgumentNullException.ThrowIfNull(text);
        AddText(text, height, colour, align, font, width);
    }

    /// <summary>The same for text put together on the spot, <c>$"{speed:F1} m/s"</c>, without garbage. The compiler chooses this one by itself.</summary>
    /// <param name="text">What to write.</param>
    /// <param name="height">How high a line is, or null for the style's.</param>
    /// <param name="colour">Its colour, or null for the style's.</param>
    /// <param name="align">Where its lines go in its width.</param>
    /// <param name="font">What to write in, or null for the style's.</param>
    /// <param name="width">How wide it is, or null for the usual.</param>
    /// <exception cref="ArgumentOutOfRangeException">The height is out of its range.</exception>
    public void Text(
        ref DefaultInterpolatedStringHandler text, float? height = null, Colour? colour = null, TextAlign align = TextAlign.Left, DisplayFont? font = null,
        BlockSize? width = null)
    {
        AddText(text.Text, height, colour, align, font, width);
        // Hands back the buffer it borrowed.
        text.Clear();
    }

    /// <summary>
    /// A button that turns a knob to a position. It has the style's accent while the knob
    /// stands there.
    /// </summary>
    /// <param name="knob">What it turns, from <see cref="ShipInstruments.Knob"/>.</param>
    /// <param name="position">What to, one of the knob's <see cref="Knob.Positions"/>.</param>
    /// <param name="label">What is written on it, or null for the position.</param>
    /// <param name="width">How wide it is, or null for the usual.</param>
    /// <exception cref="ArgumentException">The knob has no such position.</exception>
    public void Button(Knob knob, string position, string? label = null, BlockSize? width = null)
    {
        ArgumentNullException.ThrowIfNull(knob);
        ArgumentNullException.ThrowIfNull(position);
        int index = knob.Find(position);
        if (index < 0)
        {
            throw new ArgumentException($"the knob {knob.Name} has no position \"{position}\"; it has {string.Join(", ", knob.Positions)}", nameof(position));
        }
        AddButton(knob, index, knob.Index == index, label ?? position, width);
    }

    /// <summary>
    /// A button for a knob that is on or off: it turns it to its first position if it is on,
    /// and else to its second. It has the style's accent while the knob is on.
    /// </summary>
    /// <param name="knob">What it turns.</param>
    /// <param name="label">What is written on it, or null for the knob's own.</param>
    /// <param name="width">How wide it is, or null for the usual.</param>
    public void Toggle(Knob knob, string? label = null, BlockSize? width = null)
    {
        ArgumentNullException.ThrowIfNull(knob);
        AddButton(knob, knob.IsOn || knob.Positions.Count < 2 ? 0 : 1, knob.IsOn, label ?? knob.Label, width);
    }

    /// <summary>A button for each position of a knob, side by side and as wide as one another. They do for tabs as well.</summary>
    /// <param name="knob">What they turn.</param>
    /// <param name="gap">Between them.</param>
    /// <param name="width">How wide they all are, or null for the usual.</param>
    public void Choice(Knob knob, float gap = 6, BlockSize? width = null)
    {
        ArgumentNullException.ThrowIfNull(knob);
        using (Row(gap, width: width))
        {
            for (int i = 0; i < knob.Positions.Count; ++i)
            {
                AddButton(knob, i, knob.Index == i, knob.Positions[i], BlockSize.Fill);
            }
        }
    }

    /// <summary>A picture. With one of its sizes alone, it keeps its proportions.</summary>
    /// <param name="image">The picture, from <see cref="Displays.LoadImage"/>.</param>
    /// <param name="width">How wide it is, or null for a unit to each of its texels.</param>
    /// <param name="height">How high it is, or null for the same.</param>
    /// <param name="radius">Of its corners.</param>
    /// <param name="tint">As for <see cref="DisplayCanvas.Image"/>.</param>
    public void Image(DisplayImage image, BlockSize? width = null, BlockSize? height = null, float radius = 0, Colour? tint = null)
    {
        ArgumentNullException.ThrowIfNull(image);
        Add(new Block
        {
            Kind = Kind.Image,
            Wide = width ?? BlockSize.Fit,
            High = height ?? BlockSize.Fit,
            Image = image,
            Look = new BlockLook(Radius: radius),
            Colour = tint ?? new Colour(255, 255, 255),
        });
    }

    /// <summary>Room for something that the page draws itself, which it is asked to as the layout is drawn.</summary>
    /// <param name="part">What draws it. Keep one, and do not make it anew each frame.</param>
    /// <param name="width">How wide it is. It has no content to fit.</param>
    /// <param name="height">How high it is.</param>
    public void Part(IDisplayPart part, BlockSize width, BlockSize height)
    {
        ArgumentNullException.ThrowIfNull(part);
        Add(new Block { Kind = Kind.Part, Wide = width, High = height, Part = part });
    }

    /// <summary>Places all of it and draws it.</summary>
    public void Dispose()
    {
        if (_open < 0)
        {
            return;
        }
        _open = -1;
        Solve();
        Draw(0);
    }

    // With any in it that were left open. One that is closed already stays so.
    internal void Close(int block)
    {
        for (int at = _open; at >= 0; at = _blocks[at].Parent)
        {
            if (at == block)
            {
                _open = _blocks[at].Parent;
                return;
            }
        }
    }

    private LayoutBlock Open(
        Kind kind, float gap, in Sides padding, BlockSize? width, BlockSize? height, BlockAlign across, BlockAlign along, in BlockLook look)
    {
        _open = Add(new Block
        {
            Kind = kind,
            Wide = Usual(width),
            High = height ?? BlockSize.Fit,
            Padding = padding,
            Gap = gap,
            Across = across,
            Along = along,
            Look = look,
        });
        return new LayoutBlock(this, _open);
    }

    private BlockSize Usual(BlockSize? width) => width ?? (_open >= 0 && _blocks[_open].Kind == Kind.Row ? BlockSize.Fit : BlockSize.Fill);

    private void AddButton(Knob knob, int position, bool lit, string label, BlockSize? width)
    {
        int start = Keep(label);
        Add(new Block
        {
            Kind = Kind.Button,
            Wide = Usual(width),
            Padding = _style.ButtonPadding,
            Knob = knob,
            Position = position,
            Lit = lit,
            TextStart = start,
            TextLength = label.Length,
            TextHeight = _style.TextHeight,
            Font = _style.Font,
        });
    }

    private void AddText(ReadOnlySpan<char> text, float? height, Colour? colour, TextAlign align, DisplayFont? font, BlockSize? width)
    {
        float high = height ?? _style.TextHeight;
        DisplayCanvas.CheckTextHeight(high);
        int start = Keep(text);
        Add(new Block
        {
            Kind = Kind.Text,
            Wide = Usual(width),
            TextStart = start,
            TextLength = text.Length,
            TextHeight = MathF.Round(high),
            Colour = colour ?? _style.Text,
            Align = align,
            Font = font ?? _style.Font,
        });
    }

    private int Keep(ReadOnlySpan<char> text)
    {
        int start = _textLength;
        if (start + text.Length > _text.Length)
        {
            Array.Resize(ref _text, Math.Max(2 * _text.Length, start + text.Length));
        }
        text.CopyTo(_text.AsSpan(start));
        _textLength += text.Length;
        return start;
    }

    // At the end of the block that is open. The first is in none.
    private int Add(Block block)
    {
        if (_open < 0 && _count > 0)
        {
            throw new InvalidOperationException("this layout is closed; what it has is drawn");
        }
        if (_count == _blocks.Length)
        {
            Array.Resize(ref _blocks, 2 * _count);
        }
        block.Parent = _open;
        block.First = block.Last = block.Next = -1;
        int place = _count++;
        _blocks[place] = block;
        if (_open >= 0)
        {
            ref Block parent = ref _blocks[_open];
            if (parent.Last >= 0)
            {
                _blocks[parent.Last].Next = place;
            }
            else
            {
                parent.First = place;
            }
            parent.Last = place;
        }
        return place;
    }
}
