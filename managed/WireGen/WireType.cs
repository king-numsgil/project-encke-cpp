namespace Encke.WireGen;

/// <summary>What sort of thing a type is.</summary>
public enum WireKind
{
    /// <summary>Nothing: a function that returns nothing.</summary>
    Void,

    /// <summary>i8 to u64.</summary>
    Integer,

    /// <summary>bool, f32, f64, utf8.</summary>
    Scalar,

    /// <summary>One of the description's enums.</summary>
    Enum,

    /// <summary>One of the description's structs or tables.</summary>
    Struct,

    /// <summary>A pointer to any of the others.</summary>
    Pointer,
}

/// <summary>
/// A type as wire.json writes it, <c>name</c>, <c>name*</c> or
/// <c>name const*</c>, and how each language spells it.
/// </summary>
/// <param name="Kind">What sort of thing it is.</param>
/// <param name="Cpp">In C++, under src/core/types.hpp's names.</param>
/// <param name="CSharp">In C#.</param>
/// <param name="Size">Bytes on x64, and its alignment. 0 for void and structs, which never cross by value.</param>
public sealed record WireType(WireKind Kind, string Cpp, string CSharp, int Size)
{
    private static readonly Dictionary<string, WireType> s_builtin = new()
    {
        ["void"] = new(WireKind.Void, "void", "void", 0),
        ["bool"] = new(WireKind.Scalar, "bool", "bool", 1),
        ["i8"] = new(WireKind.Integer, "i8", "sbyte", 1),
        ["u8"] = new(WireKind.Integer, "u8", "byte", 1),
        ["i16"] = new(WireKind.Integer, "i16", "short", 2),
        ["u16"] = new(WireKind.Integer, "u16", "ushort", 2),
        ["i32"] = new(WireKind.Integer, "i32", "int", 4),
        ["u32"] = new(WireKind.Integer, "u32", "uint", 4),
        ["i64"] = new(WireKind.Integer, "i64", "long", 8),
        ["u64"] = new(WireKind.Integer, "u64", "ulong", 8),
        ["f32"] = new(WireKind.Scalar, "f32", "float", 4),
        ["f64"] = new(WireKind.Scalar, "f64", "double", 8),
        // A byte of UTF-8 text. C# has no such type, so it is a byte there.
        ["utf8"] = new(WireKind.Scalar, "char", "byte", 1),
    };

    /// <summary>Reads a type, looking names up in <paramref name="description"/>.</summary>
    /// <exception cref="WireException">There is no such type.</exception>
    public static WireType Parse(string text, WireDescription description)
    {
        if (text.EndsWith('*'))
        {
            string pointee = text[..^1];
            bool isConst = pointee.EndsWith(" const", StringComparison.Ordinal);
            if (isConst)
            {
                pointee = pointee[..^" const".Length];
            }
            if (pointee.Contains('*'))
            {
                throw new WireException($"\"{text}\": a pointer to a pointer is not supported");
            }
            WireType target = Parse(pointee, description);
            return new WireType(WireKind.Pointer, $"{target.Cpp}{(isConst ? " const" : "")}*", $"{target.CSharp}*", 8);
        }

        if (s_builtin.TryGetValue(text, out WireType? builtin))
        {
            return builtin;
        }
        if (description.Enums.FirstOrDefault(e => e.Name == text) is { } found)
        {
            if (!s_builtin.TryGetValue(found.Type, out WireType? storage))
            {
                throw new WireException($"{text}: an enum is stored as an integer, not \"{found.Type}\"");
            }
            return new WireType(WireKind.Enum, text, text, storage.Size);
        }
        if (description.Structs.Any(s => s.Name == text) || description.Tables.Any(t => t.Name == text))
        {
            return new WireType(WireKind.Struct, text, text, 0);
        }
        throw new WireException($"there is no type \"{text}\"");
    }
}
