using Encke;

namespace Dimmer;

public sealed class DimmerClientMod : IClientMod
{
    public void OnClientStart(ClientContext context) => context.Displays.Register("speed", new SpeedPage());
}

// The ship's speed, as bright as the knob says. The patch in patches/ adds the
// knob to the ship.
internal sealed class SpeedPage : IDisplayPage
{
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        // Null on a ship that the patch does not change.
        Knob? light = ship.Knob("dimmer_speed_light");
        byte alpha = light?.Position switch
        {
            "OFF" => 0,
            "LOW" => 90,
            _ => 255,
        };
        canvas.Text(canvas.Width / 2, 140, $"{ship.Held.Speed:F1}", 120, new Colour(255, 200, 80, alpha), TextAlign.Centre);

        if (light is not null)
        {
            // A button that is always bright turns the light up.
            float x = canvas.Width / 2 - 100;
            bool pointed = canvas.Touch(x, 320, 200, 90, light, "HIGH");
            canvas.Rectangle(x, 320, 200, 90, pointed ? new Colour(90, 80, 50) : new Colour(45, 40, 25));
            canvas.Text(canvas.Width / 2, 345, "BRIGHT", 40, new Colour(255, 255, 255), TextAlign.Centre);
        }
    }
}
