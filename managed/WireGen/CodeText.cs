using System.Text;

namespace Encke.WireGen;

/// <summary>Lines of source at an indent, and what both writers do to text.</summary>
internal sealed class CodeText
{
    private const int Width = 100;

    private readonly StringBuilder _text = new();
    private int _indent;

    public void Line(string text = "")
    {
        if (text.Length > 0)
        {
            _text.Append(' ', _indent * 4).Append(text);
        }
        _text.Append('\n');
    }

    public void Open(string? heading = null)
    {
        if (heading is not null)
        {
            Line(heading);
        }
        Line("{");
        ++_indent;
    }

    public void Close(string end = "}")
    {
        --_indent;
        Line(end);
    }

    /// <summary>A comment, wrapped, each line after <paramref name="prefix"/>.</summary>
    public void Comment(string prefix, string text)
    {
        int room = Width - (_indent * 4) - prefix.Length;
        var line = new StringBuilder();
        foreach (string word in text.Split(' ', StringSplitOptions.RemoveEmptyEntries))
        {
            if (line.Length > 0 && line.Length + 1 + word.Length > room)
            {
                Line(prefix + line);
                line.Clear();
            }
            if (line.Length > 0)
            {
                line.Append(' ');
            }
            line.Append(word);
        }
        if (line.Length > 0)
        {
            Line(prefix + line);
        }
    }

    public override string ToString() => _text.ToString();

    /// <summary>like_this to LikeThis.</summary>
    public static string Pascal(string name) =>
        string.Concat(name.Split('_').Select(part => char.ToUpperInvariant(part[0]) + part[1..]));
}
