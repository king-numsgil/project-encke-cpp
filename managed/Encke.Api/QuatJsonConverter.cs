using System.Text.Json;
using System.Text.Json.Serialization;

namespace Encke;

/// <summary>Reads and writes a <see cref="Quat"/> as <c>[w, x, y, z]</c>.</summary>
internal sealed class QuatJsonConverter : JsonConverter<Quat>
{
    public override Quat Read(ref Utf8JsonReader reader, Type typeToConvert, JsonSerializerOptions options)
    {
        double[]? parts = JsonSerializer.Deserialize<double[]>(ref reader, options);
        return parts is { Length: 4 }
            ? new Quat(parts[0], parts[1], parts[2], parts[3])
            : throw new JsonException("wanted four numbers, [w, x, y, z]");
    }

    public override void Write(Utf8JsonWriter writer, Quat value, JsonSerializerOptions options)
    {
        writer.WriteStartArray();
        writer.WriteNumberValue(value.W);
        writer.WriteNumberValue(value.X);
        writer.WriteNumberValue(value.Y);
        writer.WriteNumberValue(value.Z);
        writer.WriteEndArray();
    }
}
