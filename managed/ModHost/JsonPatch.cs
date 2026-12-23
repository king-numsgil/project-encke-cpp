using System.Globalization;
using System.Text.Json.Nodes;

namespace Encke.ModHost;

/// <summary>What a <see cref="JsonChange"/> does.</summary>
internal enum JsonOperation
{
    Add,
    Replace,
    Remove,
}

/// <summary>
/// One change to a JSON document: an operation of RFC 6902, at an RFC 6901 path.
/// docs/modding/patches.md describes both.
/// </summary>
/// <param name="Operation">What to do.</param>
/// <param name="Path">Where, such as <c>/flight/drive_g</c>.</param>
/// <param name="Value">What to put there; null for JSON's null, and for a removal.</param>
internal sealed record JsonChange(JsonOperation Operation, string Path, JsonNode? Value)
{
    /// <summary>Makes the change.</summary>
    /// <exception cref="InvalidDataException">It does not fit the document.</exception>
    public void Apply(JsonNode document)
    {
        string[] keys = Path.Split('/');
        if (keys.Length < 2 || keys[0].Length > 0)
        {
            throw new InvalidDataException("a path starts with / and names a key");
        }
        JsonNode parent = document;
        for (int i = 1; i < keys.Length - 1; ++i)
        {
            string key = Unescape(keys[i]);
            JsonNode? next = parent switch
            {
                JsonObject map => map[key],
                JsonArray list => list[Index(list, key, list.Count - 1)],
                _ => null,
            };
            parent = next ?? throw new InvalidDataException($"there is nothing at {string.Join('/', keys[..(i + 1)])}");
        }

        string last = Unescape(keys[^1]);
        switch (parent)
        {
            case JsonObject map:
                if (Operation != JsonOperation.Add && !map.ContainsKey(last))
                {
                    throw new InvalidDataException($"there is no \"{last}\" to {Operation.ToString().ToLowerInvariant()}");
                }
                if (Operation == JsonOperation.Remove)
                {
                    map.Remove(last);
                }
                else
                {
                    map[last] = Value?.DeepClone();
                }
                break;

            case JsonArray list when Operation == JsonOperation.Add:
                list.Insert(last == "-" ? list.Count : Index(list, last, list.Count), Value?.DeepClone());
                break;

            case JsonArray list:
                int at = Index(list, last, list.Count - 1);
                if (Operation == JsonOperation.Remove)
                {
                    list.RemoveAt(at);
                }
                else
                {
                    list[at] = Value?.DeepClone();
                }
                break;

            default:
                throw new InvalidDataException($"{string.Join('/', keys[..^1])} is a single value, with nothing in it");
        }
    }

    // ~1 first, or ~01 would become / and not ~1.
    private static string Unescape(string key) => key.Replace("~1", "/").Replace("~0", "~");

    private static int Index(JsonArray list, string key, int most) =>
        int.TryParse(key, NumberStyles.None, CultureInfo.InvariantCulture, out int index) && index <= most
            ? index
            : throw new InvalidDataException($"\"{key}\" is no place in a list of {list.Count}");
}
