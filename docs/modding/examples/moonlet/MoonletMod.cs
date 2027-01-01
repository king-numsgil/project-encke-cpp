using Encke;

namespace Moonlet;

public sealed class MoonletClientMod : IClientMod
{
    public void OnClientStart(ClientContext context) => context.Displays.Register("moons", new MoonsPage());
}

// What goes round the body the ship is about, how far each is from her, and which
// of them she is on her way to.
internal sealed class MoonsPage : IDisplayPage
{
    private static readonly Colour Dim = new(70, 90, 100);
    private static readonly Colour Bright = new(255, 200, 80);

    // Looking ahead takes a while, so it is done once for each readings that are held.
    private ShipReadings _readings;
    private Encounter? _next;

    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        ShipReadings now = ship.Held;
        if (now.Body is not { } body)
        {
            canvas.Text(20, 20, "NOTHING PULLS", 36, Dim);
            return;
        }
        canvas.Text(20, 20, $"ABOUT {body.Name.ToUpperInvariant()}", 36, Bright);

        float y = 90;
        foreach (CelestialBody moon in body.Moons)
        {
            // Both places are from the centre of the body they go round.
            double distance = (moon.At(now.Clock).Place - now.Place).Length;
            canvas.Text(20, y, moon.Name.ToUpperInvariant(), 32, Dim);
            canvas.Text(canvas.Width - 20, y, $"{distance / 1000:F0} km", 32, Bright, TextAlign.Right);
            y += 40;
        }

        if (now != _readings)
        {
            _readings = now;
            _next = now.FindEncounter();
        }
        if (_next is { } next)
        {
            double lowest = next.Path.Periapsis - next.Body.Radius;
            canvas.Text(20, y + 30, $"{next.Body.Name.ToUpperInvariant()} IN {next.Seconds / 3600:F1} h", 32, Bright);
            canvas.Text(20, y + 70, $"PASS AT {lowest / 1000:F0} km", 32, Dim);
        }
        else
        {
            canvas.Text(20, y + 30, "STAYS HERE", 32, Dim);
        }
    }
}
