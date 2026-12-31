using System.Text.Json;
using System.Text.Json.Nodes;

namespace Encke;

/// <summary>
/// The steps of <see cref="SaveJson.Upgrades"/>. Each knows the game as it was when files
/// had its format, in numbers of its own, so that it still does the same when the game has
/// changed again.
/// </summary>
internal static class SaveUpgrades
{
    /// <summary>
    /// From 1 to 2. Nothing pulled on anything yet, and ships hung over the Earth at rest.
    /// Each gets the velocity of a circular orbit where she is, going east, besides the one
    /// she had: left as she was, she would drop. One that was not near the Earth or its Moon,
    /// as another mod's scene might have it, is left alone.
    /// </summary>
    /// <param name="save">The file.</param>
    public static void IntoOrbit(JsonObject save)
    {
        // The Earth's centre, and what it pulls with at a metre's distance.
        var earth = new Vec3(1000000, -6121000, -700000);
        const double Pull = 9.82 * 6371000.0 * 6371000.0;

        foreach (JsonNode? node in save["ships"] as JsonArray ?? [])
        {
            if (node is not JsonObject ship || ship["near"] is not JsonObject near
                || near["body"] is not JsonValue name || !name.TryGetValue(out string? body) || body is not ("base:earth" or "base:moon")
                || ship["position"] is not { } position || ship["velocity"] is not { } velocity)
            {
                continue;
            }
            Vec3 up = position.Deserialize<Vec3>(SaveJson.Options) - earth;
            if (up.Length < 1)
            {
                continue;
            }
            // Along the ground, the way the globe turns, about +Y. Over a pole every way is
            // south or north, and any will do.
            Vec3 east = Vec3.Cross(new Vec3(0, 1, 0), up);
            if (east.Length < 1)
            {
                east = new Vec3(1, 0, 0);
            }
            Vec3 orbit = east * (Math.Sqrt(Pull / up.Length) / east.Length);
            ship["velocity"] = JsonSerializer.SerializeToNode(velocity.Deserialize<Vec3>(SaveJson.Options) + orbit, SaveJson.Options);
        }
    }
}
