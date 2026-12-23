using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.RegularExpressions;

namespace Encke.WireGen;

/// <summary>A mistake in wire.json, worded for whoever edited it.</summary>
public sealed class WireException(string message) : Exception(message);

/// <summary>One enumerator.</summary>
public sealed record WireValue(string Name, int Value, string Doc);

/// <summary>An enum, stored as the integer type <paramref name="Type"/>.</summary>
public sealed record WireEnum(string Name, string Doc, string Type, IReadOnlyList<WireValue> Values);

/// <summary>A field of a struct.</summary>
public sealed record WireField(string Name, string Type, string Doc);

/// <summary>A plain struct, laid out as C lays it out.</summary>
public sealed record WireStruct(string Name, string Doc, IReadOnlyList<WireField> Fields);

/// <summary>A parameter of a function.</summary>
public sealed record WireParameter(string Name, string Type);

/// <summary>A function pointer in a table.</summary>
public sealed record WireFunction(string Name, string Doc, string Returns, IReadOnlyList<WireParameter> Parameters);

/// <summary>A struct of function pointers, which one side fills in for the other.</summary>
public sealed record WireTable(string Name, string Doc, IReadOnlyList<WireFunction> Functions);

/// <summary>
/// managed/wire.json, checked: every type it names exists, no struct holds
/// another by value, and nothing is defined twice.
/// </summary>
public sealed partial record WireDescription(
    IReadOnlyList<WireEnum> Enums,
    IReadOnlyList<WireStruct> Structs,
    IReadOnlyList<WireTable> Tables)
{
    private static readonly JsonSerializerOptions s_options = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.SnakeCaseLower,
        UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow,
        RespectRequiredConstructorParameters = true,
        RespectNullableAnnotations = true,
        ReadCommentHandling = JsonCommentHandling.Skip,
    };

    [GeneratedRegex("^[a-z][a-z0-9]*(_[a-z0-9]+)*$")]
    private static partial Regex MemberName();

    [GeneratedRegex("^[A-Z][A-Za-z0-9]*$")]
    private static partial Regex TypeName();

    /// <summary>Reads and checks a description.</summary>
    /// <exception cref="WireException">It is not valid.</exception>
    public static WireDescription Parse(string json)
    {
        WireDescription? description;
        try
        {
            description = JsonSerializer.Deserialize<WireDescription>(json, s_options);
        }
        catch (JsonException e)
        {
            throw new WireException(e.Message);
        }
        if (description is null)
        {
            throw new WireException("the file is empty");
        }
        description.Check();
        return description;
    }

    /// <summary>
    /// A hash of everything that decides whether two builds can talk: names,
    /// types, values and order, but no comments. 64-bit FNV-1a, since it must
    /// be the same on every run and .NET's own hashes are not.
    /// </summary>
    public ulong Version()
    {
        var text = new StringBuilder();
        foreach (WireEnum e in Enums)
        {
            text.Append($"enum {e.Name}:{e.Type}{{{string.Join(",", e.Values.Select(v => $"{v.Name}={v.Value}"))}}}\n");
        }
        foreach (WireStruct s in Structs)
        {
            text.Append($"struct {s.Name}{{{string.Join(",", s.Fields.Select(f => $"{f.Name}:{f.Type}"))}}}\n");
        }
        foreach (WireTable t in Tables)
        {
            text.Append($"table {t.Name}\n");
            foreach (WireFunction f in t.Functions)
            {
                text.Append($"{f.Returns} {f.Name}({string.Join(",", f.Parameters.Select(p => $"{p.Name}:{p.Type}"))})\n");
            }
        }

        ulong hash = 14695981039346656037;
        foreach (byte b in Encoding.UTF8.GetBytes(text.ToString()))
        {
            hash = unchecked((hash ^ b) * 1099511628211);
        }
        return hash;
    }

    /// <summary>The type <paramref name="text"/> names.</summary>
    /// <exception cref="WireException">There is no such type.</exception>
    public WireType Resolve(string text) => WireType.Parse(text, this);

    /// <summary>Where each field of a struct lies, and its size, as C lays it out on x64.</summary>
    public (IReadOnlyList<int> Offsets, int Size) Layout(WireStruct s)
    {
        var offsets = new List<int>();
        int end = 0;
        int alignment = 1;
        foreach (WireField field in s.Fields)
        {
            int size = Resolve(field.Type).Size;
            end = RoundUp(end, size);
            offsets.Add(end);
            end += size;
            alignment = Math.Max(alignment, size);
        }
        return (offsets, RoundUp(end, alignment));
    }

    // Every type here is as aligned as it is large.
    private static int RoundUp(int value, int multiple) => (value + multiple - 1) / multiple * multiple;

    private void Check()
    {
        var names = new HashSet<string>();
        foreach (string name in Enums.Select(e => e.Name).Concat(Structs.Select(s => s.Name)).Concat(Tables.Select(t => t.Name)))
        {
            if (!TypeName().IsMatch(name))
            {
                throw new WireException($"type \"{name}\" must be written LikeThis");
            }
            if (!names.Add(name))
            {
                throw new WireException($"\"{name}\" is defined twice");
            }
        }

        foreach (WireEnum e in Enums)
        {
            CheckMembers(e.Name, e.Values.Select(v => v.Name));
            CheckDocs(e.Name, e.Values.Select(v => v.Doc).Prepend(e.Doc));
            if (Resolve(e.Type) is not { Kind: WireKind.Integer })
            {
                throw new WireException($"{e.Name}: an enum is stored as an integer, not \"{e.Type}\"");
            }
        }
        foreach (WireStruct s in Structs)
        {
            CheckMembers(s.Name, s.Fields.Select(f => f.Name));
            CheckDocs(s.Name, s.Fields.Select(f => f.Doc).Prepend(s.Doc));
            if (s.Fields.Count == 0)
            {
                throw new WireException($"{s.Name} has no fields");
            }
            foreach (WireField f in s.Fields)
            {
                CheckValue($"{s.Name}.{f.Name}", f.Type);
            }
        }
        foreach (WireTable t in Tables)
        {
            CheckMembers(t.Name, t.Functions.Select(f => f.Name));
            CheckDocs(t.Name, t.Functions.Select(f => f.Doc).Prepend(t.Doc));
            if (t.Functions.Count == 0)
            {
                throw new WireException($"{t.Name} has no functions");
            }
            foreach (WireFunction f in t.Functions)
            {
                string where = $"{t.Name}.{f.Name}";
                CheckMembers(where, f.Parameters.Select(p => p.Name));
                if (Resolve(f.Returns).Kind != WireKind.Void)
                {
                    CheckValue(where, f.Returns);
                }
                foreach (WireParameter p in f.Parameters)
                {
                    CheckValue($"{where}({p.Name})", p.Type);
                }
            }
        }
    }

    private static void CheckMembers(string where, IEnumerable<string> members)
    {
        var seen = new HashSet<string>();
        foreach (string name in members)
        {
            if (!MemberName().IsMatch(name))
            {
                throw new WireException($"{where}: \"{name}\" must be written like_this");
            }
            if (!seen.Add(name))
            {
                throw new WireException($"{where}: \"{name}\" is there twice");
            }
        }
    }

    private static void CheckDocs(string where, IEnumerable<string> docs)
    {
        if (docs.Any(string.IsNullOrWhiteSpace))
        {
            throw new WireException($"{where}: every type, field, value and function wants a \"doc\"");
        }
    }

    // Structs go by pointer: one larger than a register costs more by value,
    // and compilers have disagreed on how to pass the small ones.
    private void CheckValue(string where, string type)
    {
        WireKind kind;
        try
        {
            kind = Resolve(type).Kind;
        }
        catch (WireException e)
        {
            throw new WireException($"{where}: {e.Message}");
        }
        if (kind is WireKind.Struct or WireKind.Void)
        {
            throw new WireException($"{where}: \"{type}\" cannot cross by value; use a pointer");
        }
    }
}
