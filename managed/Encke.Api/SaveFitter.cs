using System.Reflection;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Text.Json.Serialization.Metadata;

namespace Encke;

/// <summary>
/// Makes what is in a save fit the type it is read into, which may have changed since. It
/// goes value by value, so that one that no longer reads costs that value and nothing
/// around it, in lists as well.
/// </summary>
/// <param name="options">How saves are written.</param>
internal sealed class SaveFitter(JsonSerializerOptions options)
{
    private readonly List<string> _dropped = [];
    private readonly List<string> _replaced = [];
    private readonly List<string> _filled = [];

    /// <summary>What the save has and the type does not.</summary>
    public IReadOnlyList<string> Dropped => _dropped;

    /// <summary>What did not read as what it is now.</summary>
    public IReadOnlyList<string> Replaced => _replaced;

    /// <summary>What the save lacks, in something that the new game has none of and with no default to go by.</summary>
    public IReadOnlyList<string> Filled => _filled;

    /// <summary>Fits a whole entry.</summary>
    /// <param name="type">What it is read into.</param>
    /// <param name="saved">The entry.</param>
    /// <param name="start">What it is in a new game.</param>
    /// <param name="name">Its name, for the lists above.</param>
    /// <returns>What to read, or null if there is nothing to be had from the entry.</returns>
    public JsonNode? Fit(Type type, JsonNode? saved, JsonNode? start, string name)
    {
        JsonNode? fitted = Fit(type, false, saved, start, () => null, name, false);
        return _replaced.Contains(name) ? null : fitted;
    }

    private JsonNode? Fit(Type type, bool nullable, JsonNode? saved, JsonNode? start, Func<JsonNode?> otherwise, string path, bool fixedCount)
    {
        if (saved is null && nullable)
        {
            return null;
        }
        JsonTypeInfo info = options.GetTypeInfo(Nullable.GetUnderlyingType(type) ?? type);
        switch (info.Kind, saved)
        {
            case (JsonTypeInfoKind.Object, JsonObject from) when info.PolymorphismOptions is null:
                return FitObject(info, from, start as JsonObject, path);
            case (JsonTypeInfoKind.Dictionary, JsonObject from):
            {
                // Exactly those that were saved: one that is not there was taken out.
                var fitted = new JsonObject();
                foreach ((string key, JsonNode? value) in from)
                {
                    fitted[key] = FitItem(info.ElementType!, value, (start as JsonObject)?[key], path);
                }
                return fitted;
            }
            case (JsonTypeInfoKind.Enumerable, JsonArray from):
            {
                var fitted = new JsonArray();
                var to = fixedCount ? start as JsonArray : null;
                for (int i = 0; i < (to?.Count ?? from.Count); ++i)
                {
                    fitted.Add(i < from.Count ? FitItem(info.ElementType!, from[i], to?[i], path) : to![i]?.DeepClone());
                }
                if (to is not null && from.Count > to.Count)
                {
                    Note(_dropped, $"{path}, all after the first {to.Count}");
                }
                return fitted;
            }
            default:
                if (saved is not null && Reads(info, saved))
                {
                    return saved.DeepClone();
                }
                Note(_replaced, path);
                return otherwise();
        }
    }

    private JsonNode? FitItem(Type type, JsonNode? saved, JsonNode? start, string path) =>
        Fit(type, !type.IsValueType || Nullable.GetUnderlyingType(type) is not null, saved, start, () => start?.DeepClone() ?? Default(type), $"{path}[]", false);

    private JsonObject FitObject(JsonTypeInfo info, JsonObject from, JsonObject? start, string path)
    {
        var fitted = new JsonObject();
        var known = new HashSet<string>();
        foreach (JsonPropertyInfo property in info.Properties)
        {
            known.Add(property.Name);
            JsonParameterInfo? parameter = property.AssociatedParameter;
            if (parameter is null && property.Set is null)
            {
                continue; // worked out from the others, and not read
            }
            bool nullable = property.PropertyType.IsValueType
                ? Nullable.GetUnderlyingType(property.PropertyType) is not null
                : parameter?.IsNullable ?? property.IsSetNullable;
            // One that is no parameter sets itself to its default, if it is left out.
            bool itself = parameter is null && !property.IsRequired;
            bool leftOut = false;
            JsonNode? Otherwise()
            {
                if (start is not null && start.TryGetPropertyValue(property.Name, out JsonNode? there))
                {
                    return there?.DeepClone();
                }
                leftOut = itself;
                return itself ? null : DefaultOf(property, nullable);
            }

            string at = $"{path}.{property.Name}";
            JsonNode? value;
            if (from.TryGetPropertyValue(property.Name, out JsonNode? saved))
            {
                bool fixedCount = Marked(parameter?.AttributeProvider) || Marked(property.AttributeProvider);
                value = Fit(property.PropertyType, nullable, saved, start?[property.Name], Otherwise, at, fixedCount);
            }
            else
            {
                if (start?.ContainsKey(property.Name) != true && !nullable && !itself && parameter is not { HasDefaultValue: true })
                {
                    Note(_filled, at);
                }
                value = Otherwise();
            }
            if (!leftOut)
            {
                fitted[property.Name] = value;
            }
        }
        foreach ((string key, _) in from)
        {
            if (!known.Contains(key))
            {
                Note(_dropped, $"{path}.{key}");
            }
        }
        return fitted;
    }

    // What a parameter is when neither the save nor a new game says.
    private JsonNode? DefaultOf(JsonPropertyInfo property, bool nullable)
    {
        if (property.AssociatedParameter is { HasDefaultValue: true, DefaultValue: { } value })
        {
            return JsonSerializer.SerializeToNode(value, property.PropertyType, options);
        }
        return nullable ? null : Default(property.PropertyType);
    }

    // Nothing, as far as a type has such a value: 0, false, no text, an empty list.
    private JsonNode? Default(Type type)
    {
        if (Nullable.GetUnderlyingType(type) is not null)
        {
            return null;
        }
        if (type == typeof(string))
        {
            return "";
        }
        if (type == typeof(Quat))
        {
            return JsonSerializer.SerializeToNode(Quat.Identity, options);
        }
        if (type.IsEnum)
        {
            // The one that is 0, or else the first: a save has their names only.
            object zero = Enum.ToObject(type, 0);
            return JsonSerializer.SerializeToNode(Enum.IsDefined(type, zero) ? zero : Enum.GetValues(type).GetValue(0), type, options);
        }
        JsonTypeInfo info = options.GetTypeInfo(type);
        return info.Kind switch
        {
            JsonTypeInfoKind.Enumerable => new JsonArray(),
            JsonTypeInfoKind.Dictionary => new JsonObject(),
            JsonTypeInfoKind.Object when info.PolymorphismOptions is null => FitObject(info, [], null, type.Name),
            _ => type.IsValueType ? JsonSerializer.SerializeToNode(Activator.CreateInstance(type), type, options) : null,
        };
    }

    private static bool Reads(JsonTypeInfo info, JsonNode saved)
    {
        try
        {
            saved.Deserialize(info);
            return true;
        }
        catch (Exception e) when (e is JsonException or InvalidOperationException or FormatException)
        {
            return false;
        }
    }

    private static bool Marked(ICustomAttributeProvider? where) => where?.IsDefined(typeof(FixedCountAttribute), inherit: false) == true;

    // Once, however many items of a list it is in.
    private static void Note(List<string> notes, string what)
    {
        if (!notes.Contains(what))
        {
            notes.Add(what);
        }
    }
}
