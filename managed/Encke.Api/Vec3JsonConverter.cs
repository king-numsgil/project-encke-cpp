using System.Text.Json;
using System.Text.Json.Serialization;

namespace Encke;

/// <summary>Reads and writes a <see cref="Vec3"/> as <c>[x, y, z]</c>.</summary>
internal sealed class Vec3JsonConverter : JsonConverter<Vec3>
{
    public override Vec3 Read(ref Utf8JsonReader reader, Type typeToConvert, JsonSerializerOptions options)
    {
        if (reader.TokenType != JsonTokenType.StartArray)
        {
            throw new JsonException("wanted three numbers, [x, y, z]");
        }
        Span<double> parts = stackalloc double[3];
        int count = 0;
        while (reader.Read() && reader.TokenType != JsonTokenType.EndArray)
        {
            if (count == parts.Length || reader.TokenType != JsonTokenType.Number)
            {
                throw new JsonException("wanted three numbers, [x, y, z]");
            }
            parts[count++] = reader.GetDouble();
        }
        return count == parts.Length
            ? new Vec3(parts[0], parts[1], parts[2])
            : throw new JsonException("wanted three numbers, [x, y, z]");
    }

    public override void Write(Utf8JsonWriter writer, Vec3 value, JsonSerializerOptions options)
    {
        writer.WriteStartArray();
        writer.WriteNumberValue(value.X);
        writer.WriteNumberValue(value.Y);
        writer.WriteNumberValue(value.Z);
        writer.WriteEndArray();
    }
}
