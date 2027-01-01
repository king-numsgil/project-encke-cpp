namespace Encke;

// Where the blocks go, and drawing them there. Widths first: what each would like, from the
// innermost out, then what it gets, from the outermost in. Only then is it known how text
// wraps, and heights go the same way. Blocks lie in the order they were added, so going
// through them forward has every block after the one it is in, and backward before it.
public sealed partial class DisplayLayout
{
    // The room that a list leaves for its bar, and how wide the bar is in it.
    private const float Bar = 24;
    private const float BarWidth = 8;
    private const float LeastHandle = 32;

    // How much of a list's height a press of the bar takes it, so that something stays in view.
    private const float PageShare = 0.85f;

    // Widths are added up in units, and lines of text are whole texels.
    private const float Slack = 0.01f;

    // What of a list is in view while it is drawn: blocks above and under it are left out.
    private float _viewTop;
    private float _viewBottom;

    private void Solve()
    {
        for (int i = _count - 1; i >= 0; --i)
        {
            ref Block block = ref _blocks[i];
            block.Width = block.Wide.How == BlockSize.Kind.Units ? block.Wide.Value : ContentWidth(in block);
        }
        for (int i = 0; i < _count; ++i)
        {
            ShareWidth(in _blocks[i]);
        }
        for (int i = _count - 1; i >= 0; --i)
        {
            ref Block block = ref _blocks[i];
            block.Content = ContentHeight(in block);
            block.Height = block.High.How == BlockSize.Kind.Units ? block.High.Value : block.Content;
        }
        for (int i = 0; i < _count; ++i)
        {
            Place(in _blocks[i]);
        }
    }

    private float ContentWidth(in Block block)
    {
        switch (block.Kind)
        {
            case Kind.Text:
            {
                DisplayFont font = block.Font ?? DisplayFont.Standard;
                int line = DisplayFont.Texels(block.TextHeight, _canvas.Scale);
                int widest = 0;
                foreach (ReadOnlySpan<char> part in _text.AsSpan(block.TextStart, block.TextLength).EnumerateLines())
                {
                    widest = Math.Max(widest, font.WidthOf(part, line));
                }
                return widest / _canvas.Scale;
            }
            case Kind.Button:
                return block.Padding.Across + _canvas.TextWidth(_text.AsSpan(block.TextStart, block.TextLength), block.TextHeight, block.Font);
            case Kind.Image:
                return block.High.How == BlockSize.Kind.Units
                    ? block.High.Value * block.Image!.Width / Math.Max(1, block.Image.Height)
                    : block.Image!.Width;
            case Kind.Row:
            {
                // Those that share get as much as one another for each part, so the one that
                // wants the most for each of its own says how much.
                float width = block.Padding.Across + Gaps(in block);
                float shares = 0;
                float most = 0;
                for (int i = block.First; i >= 0; i = _blocks[i].Next)
                {
                    ref Block child = ref _blocks[i];
                    if (child.Wide.How == BlockSize.Kind.Share)
                    {
                        shares += child.Wide.Value;
                        most = Math.Max(most, child.Width / child.Wide.Value);
                    }
                    else
                    {
                        width += child.Width;
                    }
                }
                return width + shares * most;
            }
            case Kind.Column or Kind.Scroll:
            {
                float widest = 0;
                for (int i = block.First; i >= 0; i = _blocks[i].Next)
                {
                    widest = Math.Max(widest, _blocks[i].Width);
                }
                return block.Padding.Across + widest;
            }
            default:
                return 0;
        }
    }

    private void ShareWidth(in Block block)
    {
        float inner = Math.Max(0, block.Width - block.Padding.Across);
        if (block.Kind != Kind.Row)
        {
            for (int i = block.First; i >= 0; i = _blocks[i].Next)
            {
                ref Block child = ref _blocks[i];
                child.Width = child.Wide.How switch
                {
                    BlockSize.Kind.Units => child.Width,
                    BlockSize.Kind.Fit => Math.Min(child.Width, inner),
                    _ => inner,
                };
            }
            return;
        }

        float left = inner - Gaps(in block);
        float shares = 0;
        for (int i = block.First; i >= 0; i = _blocks[i].Next)
        {
            ref Block child = ref _blocks[i];
            left -= child.Wide.How == BlockSize.Kind.Units ? child.Width : 0;
            shares += child.Wide.How == BlockSize.Kind.Share ? child.Wide.Value : 0;
        }
        for (int i = block.First; i >= 0; i = _blocks[i].Next)
        {
            ref Block child = ref _blocks[i];
            if (child.Wide.How == BlockSize.Kind.Fit)
            {
                child.Width = Math.Min(child.Width, Math.Max(0, left));
                left -= child.Width;
            }
        }
        for (int i = block.First; i >= 0; i = _blocks[i].Next)
        {
            ref Block child = ref _blocks[i];
            if (child.Wide.How == BlockSize.Kind.Share)
            {
                child.Width = Math.Max(0, left) * child.Wide.Value / shares;
            }
        }
    }

    private float ContentHeight(in Block block)
    {
        switch (block.Kind)
        {
            case Kind.Text:
            {
                // None at all still has its line, so that nothing jumps as it comes and goes.
                int lines = 0;
                ReadOnlySpan<char> rest = _text.AsSpan(block.TextStart, block.TextLength);
                while (TakeLine(in block, ref rest, out _))
                {
                    ++lines;
                }
                return Math.Max(1, lines) * block.TextHeight;
            }
            case Kind.Button:
                return block.Padding.Down + block.TextHeight;
            case Kind.Image:
                return block.Width * block.Image!.Height / Math.Max(1, block.Image.Width);
            case Kind.Column or Kind.Scroll:
            {
                // In a list there is nothing left to share, and each is as high as its content.
                float height = block.Padding.Down + Gaps(in block);
                float shares = 0;
                float most = 0;
                for (int i = block.First; i >= 0; i = _blocks[i].Next)
                {
                    ref Block child = ref _blocks[i];
                    if (child.High.How == BlockSize.Kind.Share && block.Kind == Kind.Column)
                    {
                        shares += child.High.Value;
                        most = Math.Max(most, child.Height / child.High.Value);
                    }
                    else
                    {
                        height += child.Height;
                    }
                }
                return height + shares * most;
            }
            case Kind.Row:
            {
                float highest = 0;
                for (int i = block.First; i >= 0; i = _blocks[i].Next)
                {
                    highest = Math.Max(highest, _blocks[i].Height);
                }
                return block.Padding.Down + highest;
            }
            default:
                return 0;
        }
    }

    // The height and the place of each block in this one, which has its own.
    private void Place(in Block block)
    {
        if (block.First < 0)
        {
            return;
        }
        float innerWidth = Math.Max(0, block.Width - block.Padding.Across);
        float innerHeight = Math.Max(0, block.Height - block.Padding.Down);
        float x = block.X + block.Padding.Left;
        float y = block.Y + block.Padding.Top;
        if (block.Kind == Kind.Row)
        {
            float used = Gaps(in block);
            for (int i = block.First; i >= 0; i = _blocks[i].Next)
            {
                used += _blocks[i].Width;
            }
            x += Offset(block.Along, innerWidth - used);
            for (int i = block.First; i >= 0; i = _blocks[i].Next)
            {
                ref Block child = ref _blocks[i];
                child.Height = child.High.How == BlockSize.Kind.Share ? innerHeight : Shrunk(in child, innerHeight);
                child.X = x;
                child.Y = y + Offset(block.Across, innerHeight - child.Height);
                x += child.Width + block.Gap;
            }
            return;
        }

        if (block.Kind == Kind.Scroll)
        {
            y -= Math.Min(_canvas.ScrollOf(block.List!), MostScroll(in block));
        }
        else
        {
            y += Offset(block.Along, ShareHeight(in block, innerHeight));
        }
        for (int i = block.First; i >= 0; i = _blocks[i].Next)
        {
            ref Block child = ref _blocks[i];
            child.X = x + Offset(block.Across, innerWidth - child.Width);
            child.Y = y;
            y += child.Height + block.Gap;
        }
    }

    // What a column's blocks leave of its height.
    private float ShareHeight(in Block block, float inner)
    {
        float left = inner - Gaps(in block);
        float shares = 0;
        for (int i = block.First; i >= 0; i = _blocks[i].Next)
        {
            ref Block child = ref _blocks[i];
            if (child.High.How == BlockSize.Kind.Share)
            {
                shares += child.High.Value;
            }
            else
            {
                child.Height = Shrunk(in child, Math.Max(0, left));
                left -= child.Height;
            }
        }
        if (shares == 0)
        {
            return left;
        }
        for (int i = block.First; i >= 0; i = _blocks[i].Next)
        {
            ref Block child = ref _blocks[i];
            if (child.High.How == BlockSize.Kind.Share)
            {
                child.Height = Math.Max(0, left) * child.High.Value / shares;
            }
        }
        return 0;
    }

    // A list that fits its content scrolls rather than reach out of its room.
    private static float Shrunk(in Block block, float room) =>
        block.Kind == Kind.Scroll && block.High.How == BlockSize.Kind.Fit ? Math.Min(block.Height, room) : block.Height;

    private static float MostScroll(in Block block) => block.Content - block.Height is var over && over > Slack ? over : 0;

    private static float Offset(BlockAlign align, float free) => align switch
    {
        BlockAlign.Centre => Math.Max(0, free) / 2,
        BlockAlign.End => Math.Max(0, free),
        _ => 0,
    };

    private float Gaps(in Block block)
    {
        int count = 0;
        for (int i = block.First; i >= 0; i = _blocks[i].Next)
        {
            ++count;
        }
        return Math.Max(0, count - 1) * block.Gap;
    }

    // The next line of a text in the width it has got. False once there is none.
    private bool TakeLine(in Block block, ref ReadOnlySpan<char> rest, out ReadOnlySpan<char> line)
    {
        line = default;
        if (rest.IsEmpty)
        {
            return false;
        }
        (int length, int next) = (block.Font ?? DisplayFont.Standard).Break(
            rest, DisplayFont.Texels(block.TextHeight, _canvas.Scale), (int)((block.Width + Slack) * _canvas.Scale));
        line = rest[..length];
        rest = rest[next..];
        return true;
    }

    // Edges on whole texels, or they would be blurred: each by itself, so that blocks that touch still do.
    private float Snap(float at) => MathF.Round(at * _canvas.Scale) / _canvas.Scale;

    private void Draw(int place)
    {
        ref readonly Block block = ref _blocks[place];
        float x = Snap(block.X);
        float y = Snap(block.Y);
        float width = Snap(block.X + block.Width) - x;
        float height = Snap(block.Y + block.Height) - y;
        if (block.Look.Fill is { } fill)
        {
            _canvas.Rectangle(x, y, width, height, fill, block.Look.Radius);
        }
        if (block.Look.Line is { } edge)
        {
            _canvas.Outline(x, y, width, height, block.Look.LineWidth, edge, block.Look.Radius);
        }
        switch (block.Kind)
        {
            case Kind.Text:
                DrawText(in block, x, y, width);
                break;
            case Kind.Button:
                DrawButton(in block, x, y, width, height);
                break;
            case Kind.Image:
                _canvas.Image(x, y, width, height, block.Image!, block.Look.Radius, block.Colour);
                break;
            case Kind.Part:
                block.Part!.Draw(_canvas, x, y, width, height);
                break;
            case Kind.Scroll:
                DrawList(in block, x, y, width, height);
                break;
            case Kind.Column or Kind.Row:
                for (int i = block.First; i >= 0; i = _blocks[i].Next)
                {
                    Draw(i);
                }
                break;
        }
    }

    private void DrawText(in Block block, float x, float y, float width)
    {
        float at = block.Align switch
        {
            TextAlign.Centre => x + width / 2,
            TextAlign.Right => x + width,
            _ => x,
        };
        ReadOnlySpan<char> rest = _text.AsSpan(block.TextStart, block.TextLength);
        while (TakeLine(in block, ref rest, out ReadOnlySpan<char> line))
        {
            if (!line.IsEmpty)
            {
                _canvas.AddText(at, y, line, block.TextHeight, block.Colour, block.Align, block.Font);
            }
            y += block.TextHeight;
        }
    }

    private void DrawButton(in Block block, float x, float y, float width, float height)
    {
        bool pointed = _canvas.Touch(x, y, width, height, block.Knob!, block.Knob!.Positions[block.Position]);
        _canvas.Rectangle(x, y, width, height, block.Lit ? _style.Accent : pointed ? _style.Raised : _style.Surface, _style.Radius);
        if (pointed || _style.Line is not null)
        {
            _canvas.Outline(x, y, width, height, 2, pointed ? _style.Text : _style.Line!.Value, _style.Radius);
        }
        _canvas.AddText(x + width / 2, y + (height - block.TextHeight) / 2, _text.AsSpan(block.TextStart, block.TextLength), block.TextHeight,
            block.Lit ? _style.OnAccent : _style.Text, TextAlign.Centre, block.Font);
    }

    private void DrawList(in Block block, float x, float y, float width, float height)
    {
        float most = MostScroll(in block);
        int scroll = most > 0 ? _canvas.AddScroll(new Edges(x, y, x + width, y + height), block.List!, most, PageShare * height) : -1;

        (float top, float bottom) = (_viewTop, _viewBottom);
        bool inner = bottom > top;
        _viewTop = inner ? Math.Max(top, y) : y;
        _viewBottom = inner ? Math.Min(bottom, y + height) : y + height;
        using (_canvas.Clip(x, y, width - Bar, height))
        {
            for (int i = block.First; i >= 0; i = _blocks[i].Next)
            {
                if (_blocks[i].Y < _viewBottom && _blocks[i].Y + _blocks[i].Height > _viewTop)
                {
                    Draw(i);
                }
            }
        }
        (_viewTop, _viewBottom) = (top, bottom);

        if (scroll >= 0)
        {
            DrawBar(scroll, x + width - Bar, y, height, most, Math.Min(_canvas.ScrollOf(block.List!), most));
        }
    }

    private void DrawBar(int scroll, float x, float y, float height, float most, float at)
    {
        float handle = Math.Min(height, Math.Max(LeastHandle, height * height / (height + most)));
        float top = Snap(y + (height - handle) * at / most);
        float under = top + handle;
        bool up = at > 0 && _canvas.TouchScroll(x, y, Bar, top - y, scroll, -1);
        bool down = at < most && _canvas.TouchScroll(x, under, Bar, y + height - under, scroll, 1);

        float left = x + (Bar - BarWidth) / 2;
        _canvas.Rectangle(left, y, BarWidth, height, _style.Surface, BarWidth / 2);
        if (up || down)
        {
            _canvas.Rectangle(left, up ? y : under, BarWidth, up ? top - y : y + height - under, _style.Raised, BarWidth / 2);
        }
        _canvas.Rectangle(left, top, BarWidth, handle, _style.Dim, BarWidth / 2);
    }
}
