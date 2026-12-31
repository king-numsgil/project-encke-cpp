using Encke;

namespace Gauge;

// The client half: the game looks for one public class that implements
// IClientMod, and creates it once it can draw.
public sealed class GaugeClientMod : IClientMod
{
    public void OnClientStart(ClientContext context)
    {
        // To everyone else the page is "gauge:speed". The patch in patches/
        // puts it on the pilot's left display.
        context.Displays.Register("speed", new SpeedPage());
    }
}

// A dial from 0 to 10 km/s, with the speed in figures under it, and how low the
// ship's orbit takes her.
internal sealed class SpeedPage : IDisplayPage
{
    // Degrees clockwise from straight up: from the lower left, over the top,
    // to the lower right.
    private const float From = -120;
    private const float To = 120;
    private const double FullScale = 10000;

    private static readonly Colour Dim = new(70, 90, 100);
    private static readonly Colour Bright = new(255, 200, 80);

    // Called every frame for each display that shows the page. The canvas
    // starts empty, so everything is drawn anew.
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        float x = canvas.Width / 2;
        float y = canvas.Height / 2;

        // The dial, and over it as much of it as the speed fills. What moves
        // uses the live readings.
        float filled = (float)Math.Clamp(ship.Live.Speed / FullScale, 0, 1);
        canvas.Arc(x, y, 180, From, To, 6, Dim);
        canvas.Arc(x, y, 180, From, From + filled * (To - From), 18, Bright);

        // Figures use the held ones, which change slowly enough to read.
        canvas.Text(x, y - 40, $"{ship.Held.Speed:F1}", 80, Bright, TextAlign.Centre);
        canvas.Text(x, y + 50, "m/s", 40, Dim, TextAlign.Centre);

        // The orbit is there wherever something pulls on her. Its distances are from
        // the planet's centre.
        if (ship.Held.Orbit is { } orbit)
        {
            double lowest = orbit.Periapsis - ship.Held.BodyRadius;
            canvas.Text(x, y + 130, $"lowest {lowest / 1000:F1} km", 36, Dim, TextAlign.Centre);
        }
    }
}
